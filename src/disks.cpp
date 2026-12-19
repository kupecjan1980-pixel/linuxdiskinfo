#include "disks.h"

#include "flash.h"
#include "hardware.h"
#include "health.h"
#include "usbbridge.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <unistd.h>

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusReply>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>
#include <QStorageInfo>
#include <QUrl>

using InterfaceMap = QMap<QString, QVariantMap>;
using ObjectMap = QMap<QDBusObjectPath, InterfaceMap>;
Q_DECLARE_METATYPE(InterfaceMap)
Q_DECLARE_METATYPE(ObjectMap)

static const char *Service = "org.freedesktop.UDisks2";
static const char *DriveIface = "org.freedesktop.UDisks2.Drive";
static const char *AtaIface = "org.freedesktop.UDisks2.Drive.Ata";
static const char *NvmeIface = "org.freedesktop.UDisks2.NVMe.Controller";
static const char *BlockIface = "org.freedesktop.UDisks2.Block";
static const char *FsIface = "org.freedesktop.UDisks2.Filesystem";
static const char *PartIface = "org.freedesktop.UDisks2.Partition";

DiskMonitor::DiskMonitor(QObject *parent) : QObject(parent) {
    qDBusRegisterMetaType<InterfaceMap>();
    qDBusRegisterMetaType<ObjectMap>();
    // udisks itself polls S.M.A.R.T. every ten minutes; rereading its cache
    // once a minute is cheap and keeps the temperature current.
    m_timer.setInterval(60 * 1000);
    connect(&m_timer, &QTimer::timeout, this, [this] { refresh(false); });
    m_timer.start();
    // Plugging in a stick or card, or mounting it, shows up by itself. One
    // plug makes many signals, so wait until they settle.
    m_hotplug.setSingleShot(true);
    m_hotplug.setInterval(800);
    connect(&m_hotplug, &QTimer::timeout, this, &DiskMonitor::read);
    auto bus = QDBusConnection::systemBus();
    for (const char *signal : {"InterfacesAdded", "InterfacesRemoved"})
        bus.connect(Service, "/org/freedesktop/UDisks2", "org.freedesktop.DBus.ObjectManager", signal, this, SLOT(hotplug()));
    for (const char *iface : {DriveIface, FsIface})
        bus.connect(Service, QString(), "org.freedesktop.DBus.Properties", "PropertiesChanged", QStringList{iface}, QString(),
                    this, SLOT(hotplug()));
    read();
}

DiskMonitor::~DiskMonitor() {
    if (!m_helper)
        return;
    // Its input closing ends the helper.
    m_helper->disconnect(this);
    m_helper->closeWriteChannel();
    m_helper->waitForFinished(1000);
}

void DiskMonitor::setCurrent(int index) {
    if (m_disks.isEmpty())
        index = 0;
    else
        index = (index % m_disks.size() + m_disks.size()) % m_disks.size();
    if (index == m_current)
        return;
    m_current = index;
    emit currentChanged();
}

void DiskMonitor::readBridges() {
    if (m_bridgeDevices.isEmpty())
        return;
    m_bridgeError.clear();
    m_bridgeBusy = true;
    if (!m_helper) {
        m_helper = new QProcess(this);
        m_helper->setProgram("pkexec");
        const bool ready = UsbBridge::isSetUp() && !m_helperFailed;
        m_helper->setArguments(ready ? QStringList{UsbBridge::HelperPath, "bridge-helper"}
                                     : QStringList{QCoreApplication::applicationFilePath(), "bridge-setup"});
        connect(m_helper, &QProcess::readyReadStandardOutput, this, &DiskMonitor::helperOutput);
        connect(m_helper, &QProcess::finished, this, [this](int code) {
            // pkexec exits 126 when the password dialog is dismissed and
            // 127 when no polkit agent could ask.
            m_bridgeError = code == 126 ? tr("Administrator access was not granted.")
                          : code == 127 ? tr("No password dialog could be shown (is a polkit agent running?).")
                          : tr("The helper stopped (exit code %1).").arg(code);
            m_bridgeBusy = false;
            m_helperFailed = true;   // (not started by itself again; the button sets it up anew)
            m_helperPending = 0;
            m_helper->deleteLater();
            m_helper = nullptr;
            emit changed();
        });
        connect(m_helper, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart) {
                m_helperFailed = true;
                m_helper->deleteLater();
                m_helper = nullptr;
                m_bridgeError = tr("pkexec is not installed, so administrator access cannot be asked for.");
                m_bridgeBusy = false;
                emit changed();
            }
        });
        m_helper->start();
    }
    emit changed();
    askHelper(true);
}

// Reads and writes the disk has completed; pass-through commands don't count.
static quint64 ioCount(const QString &device) {
    QFile f("/sys/block/" + QFileInfo(device).fileName() + "/stat");
    const auto n = f.open(QIODevice::ReadOnly) ? f.readAll().simplified().split(' ') : QList<QByteArray>{};
    return n.size() > 4 ? n.at(0).toULongLong() + n.at(4).toULongLong() : 0;
}

// Asking wakes the drive. So the minute timer (wake = false) only asks one
// that has been used since the last time, and leaves an idle one asleep with
// its last numbers shown; one that did not answer is left alone, too, since
// every such attempt ends with the kernel resetting the enclosure.
void DiskMonitor::askHelper(bool wake) {
    if (!m_helper || m_helperPending > 0)
        return;
    for (const auto &device : std::as_const(m_bridgeDevices)) {
        if (!wake && (m_bridgeFailed.contains(device) || ioCount(device) == m_bridgeIos.value(device)))
            continue;
        m_helper->write(QFile::encodeName(device) + "\n");
        ++m_helperPending;
    }
}

void DiskMonitor::helperOutput() {
    while (m_helper && m_helper->canReadLine()) {
        const auto answer = QJsonDocument::fromJson(m_helper->readLine()).object();
        const QString device = answer.value("device").toString();
        const QVariantMap data = UsbBridge::parse(QByteArray::fromBase64(answer.value("identify").toString().toLatin1()),
                                                  QByteArray::fromBase64(answer.value("smart").toString().toLatin1()));
        m_bridgeIos.insert(device, ioCount(device));
        if (!data.isEmpty()) {
            m_bridgeData.insert(device, data);
            m_bridgeFailed.remove(device);
        } else {
            m_bridgeFailed.insert(device);
            m_bridgeError = tr("%1: %2").arg(device, answer.value("error").toString(tr("the drive's answer could not be read")));
        }
        if (m_helperPending > 0 && --m_helperPending == 0) {
            m_bridgeBusy = false;
            m_helperFailed = false;
            read();
        }
    }
}

void DiskMonitor::next() { setCurrent(m_current + 1); }
void DiskMonitor::previous() { setCurrent(m_current - 1); }

void DiskMonitor::refresh(bool smartUpdate) {
    askHelper(smartUpdate);   // drives behind a USB bridge, once the helper runs
    if (!smartUpdate || m_pending > 0) {
        if (m_pending == 0)
            read();
        return;
    }
    // Ask each drive for fresh numbers, then read once they have all answered.
    // nowakeup keeps sleeping hard disks asleep, and no interaction means a
    // policy that wants a password fails quietly instead of popping a dialog.
    QVariantMap options{{"nowakeup", true}, {"auth.no_user_interaction", true}};
    auto bus = QDBusConnection::systemBus();
    for (const auto &d : std::as_const(m_disks)) {
        const auto map = d.toMap();
        const QString kind = map.value("kind").toString();
        // Drives behind a USB bridge are read by the helper, not udisks.
        if (kind == "none" || kind == "flash" || map.contains("bridge"))
            continue;
        auto message = QDBusMessage::createMethodCall(Service, map.value("path").toString(),
                                                      kind == "nvme" ? NvmeIface : AtaIface, "SmartUpdate");
        message << options;
        ++m_pending;
        auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message, 30000), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
            watcher->deleteLater();
            if (--m_pending == 0)
                read();
        });
    }
    if (m_pending == 0)
        read();
}

static QString deviceName(const QVariant &v) {
    QByteArray bytes = v.toByteArray();
    while (bytes.endsWith('\0'))
        bytes.chop(1);
    return QString::fromLocal8Bit(bytes);
}

static QStringList mountPoints(const QVariant &v) {
    QStringList out;
    if (!v.canConvert<QDBusArgument>())
        return out;
    const auto arg = v.value<QDBusArgument>();
    arg.beginArray();
    while (!arg.atEnd()) {
        QByteArray b;
        arg >> b;
        out << deviceName(b);
    }
    arg.endArray();
    return out;
}

// The mounts a person recognizes. Btrfs subvolumes and Fedora Atomic's
// ostree bind mounts list the same filesystem many times (/sysroot, /etc,
// /var/log, /usr/share/…), which says nothing about the disk.
static QStringList usefulMounts(QStringList all) {
    if (all.contains("/sysroot") && !all.contains("/"))
        all << "/";
    QStringList out;
    static const QRegularExpression noise("^/(sysroot|etc|usr|snap|var/(log|cache|lib|tmp|spool|opt)|var$|var/home$)");
    for (const auto &m : std::as_const(all))
        if (!m.isEmpty() && !noise.match(m).hasMatch())
            out << m;
    // On Fedora Atomic /home is a symlink to /var/home; show the familiar name.
    if (all.contains("/var/home") && !all.contains("/home"))
        out << "/home";
    return out;
}

static QString readFile(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

// "8.0 GT/s PCIe" and "4" -> "PCIe 3.0 x4".
static QString pcieText(const QString &speed, const QString &width) {
    static const QList<QPair<double, QString>> gens{{2.5, "1.0"}, {5, "2.0"}, {8, "3.0"},
                                                    {16, "4.0"}, {32, "5.0"}, {64, "6.0"}};
    const double gt = speed.section(' ', 0, 0).toDouble();
    for (const auto &g : gens)
        if (qFuzzyCompare(gt, g.first))
            return QString("PCIe %1 x%2").arg(g.second, width);
    return speed.isEmpty() ? QString() : QString("%1 x%2").arg(speed, width);
}

// One PCIe lane's usable bandwidth in MB/s, by transfer rate: 8b/10b coding
// up to 5 GT/s, 128b/130b from 8 GT/s, and FLIT mode at 64 GT/s.
static double laneMBps(double gt) {
    if (gt <= 5.0) return gt * 100;
    if (gt >= 64) return 7563;
    return gt * 1000 / 8 * 128 / 130;
}

// What the drive's link runs at, with the usable bandwidth and whether
// anything holds it back; and what the drive and the port it is plugged
// into can do.
static QPair<QString, QString> pcieLink(const QString &device) {
    const QString port = QFileInfo(device).absolutePath() + "/";
    auto gt = [](const QString &s) { return s.section(' ', 0, 0).toDouble(); };
    const QString nowSpeed = readFile(device + "/current_link_speed"), nowWidth = readFile(device + "/current_link_width");
    const QString maxSpeed = readFile(device + "/max_link_speed"), maxWidth = readFile(device + "/max_link_width");
    const QString portSpeed = readFile(port + "max_link_speed"), portWidth = readFile(port + "max_link_width");
    if (nowSpeed.isEmpty())
        return {};
    // "PCIe 3.0 x4" -> "4 lanes of PCIe 3.0" (translated, with the language's plural of "lane").
    auto lanes = [](const QString &speed, const QString &width) {
        return QCoreApplication::translate("Disks", "%n lanes of %1", nullptr, width.toInt()).arg(pcieText(speed, width).section(' ', 0, 1));
    };
    const double mbps = laneMBps(gt(nowSpeed)) * nowWidth.toInt();
    QString now = QString("%1 (≈ %2 GB/s)").arg(lanes(nowSpeed, nowWidth), QLocale().toString(mbps / 1000, 'f', 1));
    // The link trains to the best both ends support.
    const double bestGt = portSpeed.isEmpty() ? gt(maxSpeed) : qMin(gt(maxSpeed), gt(portSpeed));
    const int bestWidth = portWidth.isEmpty() ? maxWidth.toInt() : qMin(maxWidth.toInt(), portWidth.toInt());
    if (gt(nowSpeed) >= bestGt && nowWidth.toInt() >= bestWidth)
        now += gt(portSpeed) < gt(maxSpeed) || portWidth.toInt() < maxWidth.toInt() ? QCoreApplication::translate("Disks", " · limited by the port") : QCoreApplication::translate("Disks", " · full speed");
    else
        now += QCoreApplication::translate("Disks", " · slower than both ends support");
    QStringList supported;
    if (!maxSpeed.isEmpty())
        supported << QCoreApplication::translate("Disks", "drive: %1").arg(lanes(maxSpeed, maxWidth));
    // 19 Dec 2026: the port is the processor's or chipset's side. It can offer more lanes than the slot has wired
    // (DeskMini X600: the Phoenix bridge says x8, the M.2 slot has 4), and sysfs cannot tell the slot's wiring.
    if (!portSpeed.isEmpty())
        supported << (portWidth.toInt() > maxWidth.toInt()
                      ? QCoreApplication::translate("Disks", "processor or chipset port: up to %1 (the slot itself may have fewer)").arg(lanes(portSpeed, portWidth))
                      : QCoreApplication::translate("Disks", "port: %1").arg(lanes(portSpeed, portWidth)));
    return {now, supported.join(" · ")};
}

static QString sataText(const QString &spd) {
    if (spd.startsWith("6.0")) return "SATA/600";
    if (spd.startsWith("3.0")) return "SATA/300";
    if (spd.startsWith("1.5")) return "SATA/150";
    return {};
}

static QList<Health::AtaAttribute> ataAttributes(const QString &path) {
    QList<Health::AtaAttribute> list;
    auto message = QDBusMessage::createMethodCall(Service, path, AtaIface, "SmartGetAttributes");
    message << QVariantMap{};
    const auto reply = QDBusConnection::systemBus().call(message, QDBus::Block, 5000);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
        return list;
    const auto arg = reply.arguments().first().value<QDBusArgument>();
    arg.beginArray();
    while (!arg.atEnd()) {
        uchar id;
        QString name;
        quint16 flags;
        int value, worst, threshold, unit;
        qint64 pretty;
        QVariantMap expansion;
        arg.beginStructure();
        arg >> id >> name >> flags >> value >> worst >> threshold >> pretty >> unit >> expansion;
        arg.endStructure();
        list.append({id, name, flags, value, worst, threshold, pretty, unit});
    }
    arg.endArray();
    return list;
}

static QVariantMap nvmeAttributes(const QString &path) {
    auto message = QDBusMessage::createMethodCall(Service, path, NvmeIface, "SmartGetAttributes");
    message << QVariantMap{};
    const auto reply = QDBusConnection::systemBus().call(message, QDBus::Block, 5000);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
        return {};
    return qdbus_cast<QVariantMap>(reply.arguments().first());
}

static QVariantMap row(const QString &id, const QString &name, const QVariant &current, const QVariant &worst,
                       const QVariant &threshold, const QString &raw, const QString &status) {
    return {{"id", id}, {"name", name}, {"current", current}, {"worst", worst},
            {"threshold", threshold}, {"raw", raw}, {"status", status}};
}

// Made-up drives for screenshots (LINUXDISKINFO_DEMO=1), so no real serial
// numbers end up in the README.
static QVariantList demoDisks() {
    auto disk = [](const QString &model, const QString &size, const QString &health, int life, int temp,
                   const QString &tempStatus, const QString &mount, const QString &kind) {
        QVariantList rows;
        if (kind == "nvme")
            rows << row("01", "Critical Warning", {}, {}, {}, "0", "good")
                 << row("02", "Composite Temperature", {}, {}, {}, QString("%1 °C").arg(temp), tempStatus)
                 << row("03", "Available Spare", {}, {}, {}, "100 %", "good")
                 << row("04", "Available Spare Threshold", {}, {}, {}, "10 %", "good")
                 << row("05", "Percentage Used", {}, {}, {}, QString("%1 %").arg(100 - life), "good")
                 << row("06", "Data Units Read", {}, {}, {}, "4,120,733", "good")
                 << row("07", "Data Units Written", {}, {}, {}, "6,834,190", "good")
                 << row("0B", "Power Cycles", {}, {}, {}, "812", "good")
                 << row("0C", "Power On Hours", {}, {}, {}, "3,402", "good")
                 << row("0D", "Unsafe Shutdowns", {}, {}, {}, "37", "good")
                 << row("0E", "Media and Data Integrity Errors", {}, {}, {}, "0", "good");
        else
            rows << row("01", "Raw Read Error Rate", 100, 100, 62, "0", "good")
                 << row("05", "Reallocated Sector Count", 100, 100, 5, health == "caution" ? "8" : "0", health)
                 << row("09", "Power On Hours", 61, 61, 0, "17,288 h", "good")
                 << row("0C", "Power Cycle Count", 98, 98, 0, "2,104", "good")
                 << row("C2", "Temperature", 146, 140, 0, QString("%1 °C").arg(temp), tempStatus)
                 << row("C5", "Current Pending Sector Count", 100, 100, 0, "0", "good");
        return QVariantMap{{"path", model}, {"model", model}, {"serial", "DEMO0000000001"}, {"firmware", "1.0"},
                           {"size", size}, {"device", "/dev/demo"}, {"mountText", mount}, {"shortMount", mount},
                           {"rotation", kind == "nvme" ? "---- (SSD)" : "5400 RPM"}, {"kind", kind},
                           {"interface", kind == "nvme" ? "NVM Express" : "Serial ATA"},
                           {"transfer", kind == "nvme" ? "PCIe 4.0 x4 | PCIe 4.0 x4" : "SATA/600 | SATA/600"},
                           {"standard", kind == "nvme" ? "NVM Express 1.4" : "----"},
                           {"features", kind == "nvme" ? "S.M.A.R.T., TRIM, VolatileWriteCache" : "S.M.A.R.T., APM, NCQ"},
                           {"temperature", temp}, {"temperatureStatus", tempStatus}, {"health", health},
                           {"life", life}, {"powerOnHours", kind == "nvme" ? "3,402 h" : "17,288 h"},
                           {"powerOnCount", kind == "nvme" ? "812" : "2,104"},
                           {"hostReads", kind == "nvme" ? "2,110 GB" : "----"},
                           {"hostWrites", kind == "nvme" ? "3,499 GB" : "----"}, {"attributes", rows},
                           {"hardware", kind == "nvme"
                                ? QVariantMap{{"product", "Example SSD · M.2 2280, PCIe 4.0 x4"}, {"controller", "Example E1 controller"},
                                              {"dram", "None (HMB)"}, {"nand", "232-layer TLC"}}
                                : QVariantMap{{"product", "Example HDD · 3.5\""}, {"cache", "64 MB"},
                                              {"notes", "7200 RPM, conventional (CMR) recording."}}}};
    };
    return {disk("Example NVMe SSD 2TB", "2,000.4 GB", "good", 97, 41, "good", "/", "nvme"),
            disk("Example HDD 1TB", "1,000.2 GB", "caution", -1, 38, "good", "/data", "ata"),
            disk("Example HDD 500GB", "500.1 GB", "good", -1, 52, "caution", "/backup", "ata")};
}

void DiskMonitor::read() {
    if (qEnvironmentVariableIsSet("LINUXDISKINFO_DEMO")) {
        m_disks = demoDisks();
        m_updated = QLocale().toString(QTime(10, 30), QLocale::ShortFormat);
        emit changed();
        return;
    }
    auto bus = QDBusConnection::systemBus();
    QDBusInterface manager(Service, "/org/freedesktop/UDisks2", "org.freedesktop.DBus.ObjectManager", bus);
    QDBusReply<ObjectMap> reply = manager.call("GetManagedObjects");
    if (!reply.isValid()) {
        m_error = tr("Cannot reach udisks (%1). Install udisks2 and make sure its service can start.")
                      .arg(reply.error().message());
        m_disks.clear();
        emit changed();
        return;
    }
    const ObjectMap objects = reply.value();

    // Map each drive to its whole-disk device and to the places its
    // filesystems are mounted, following unlocked LUKS devices back to the
    // partition they live on.
    QHash<QString, QString> driveOfBlock, wholeDevice;
    QHash<QString, quint64> wholeSize;
    QHash<QString, QStringList> mounts;
    QHash<QString, QVariantList> volumes;   // filesystems of each drive, for flash media
    for (auto it = objects.begin(); it != objects.end(); ++it) {
        const auto block = it.value().value(BlockIface);
        if (block.isEmpty())
            continue;
        const QString drive = block.value("Drive").value<QDBusObjectPath>().path();
        if (drive.size() > 1)
            driveOfBlock.insert(it.key().path(), drive);
        // (an eMMC's boot and RPMB areas are whole devices of their own)
        static const QRegularExpression emmcArea("mmcblk\\d+(boot\\d+|rpmb)$");
        if (drive.size() > 1 && !it.value().contains(PartIface) && !emmcArea.match(deviceName(block.value("Device"))).hasMatch()) {
            wholeDevice.insert(drive, deviceName(block.value("Device")));
            wholeSize.insert(drive, block.value("Size").toULongLong());
        }
    }
    for (auto it = objects.begin(); it != objects.end(); ++it) {
        const auto block = it.value().value(BlockIface);
        if (block.isEmpty() || !it.value().contains(FsIface))
            continue;
        QString owner = it.key().path();
        for (int hops = 0; hops < 3 && !driveOfBlock.contains(owner); ++hops)
            owner = objects.value(QDBusObjectPath(owner)).value(BlockIface).value("CryptoBackingDevice")
                        .value<QDBusObjectPath>().path();
        const QString drive = driveOfBlock.value(owner);
        if (!drive.isEmpty()) {
            const QStringList at = mountPoints(it.value().value(FsIface).value("MountPoints"));
            mounts[drive] << at;
            volumes[drive] << QVariantMap{{"device", deviceName(block.value("Device"))}, {"label", block.value("IdLabel")},
                                          {"type", block.value("IdVersion").toString().startsWith("FAT") ? block.value("IdVersion") : block.value("IdType")},
                                          {"size", block.value("Size")}, {"mount", at.value(0)}};
        }
    }

    QList<QVariantMap> found;
    QStringList bridgeDevices;
    for (auto it = objects.begin(); it != objects.end(); ++it) {
        const auto drive = it.value().value(DriveIface);
        if (drive.isEmpty())
            continue;
        const QString path = it.key().path();
        // Some NVMe drives report a size of 0 on the drive object (seen with
        // udisks 2.11 on Fedora), so the whole-disk block device has the
        // final word. Card readers and optical drives without media have
        // neither and are left out.
        const quint64 size = qMax(drive.value("Size").toULongLong(), wholeSize.value(path));
        if (size == 0 || drive.value("Optical").toBool())
            continue;

        QVariantMap d;
        const QString device = wholeDevice.value(path);
        const QString sysBlock = "/sys/block/" + QFileInfo(device).fileName();
        const int rotation = drive.value("RotationRate").toInt();
        const QString bus = drive.value("ConnectionBus").toString();
        const bool isNvme = it.value().contains(NvmeIface);
        const bool isAta = it.value().contains(AtaIface);
        QString modelName = drive.value("Model").toString(), revision = drive.value("Revision").toString();
        QString serial = drive.value("Serial").toString(), vendor = drive.value("Vendor").toString();

        // An NVMe drive in a USB enclosure: udisks sees only a SCSI disk, so
        // its data comes through the bridge chip (see usbbridge.h).
        UsbBridge::Info bridge;
        QVariantMap bridged;
        if (bus == "usb") {
            // (an external SATA disk is under AtaIface and needs no bridge tricks, only its USB speed)
            bridge = UsbBridge::detect(sysBlock);
            if (isNvme || isAta)
                bridge.chip = UsbBridge::Chip::None;
            d["usbSpeed"] = UsbBridge::shortSpeed(bridge.mbps);
            if (bridge.chip != UsbBridge::Chip::None) {
                bridgeDevices << device;
                bridged = m_bridgeData.value(device);
                // Run as root (or by a member of the disk group) there is
                // no need for the helper.
                if (bridged.isEmpty() && !m_helper && access(QFile::encodeName(device).constData(), R_OK) == 0) {
                    const auto raw = UsbBridge::read(device, bridge.chip);
                    bridged = UsbBridge::parse(raw.identify, raw.smart);
                    if (!bridged.isEmpty())
                        m_bridgeData.insert(device, bridged);
                }
                d["bridge"] = bridge.name;
                d["bridgeNeedsAccess"] = bridged.isEmpty();
                if (!bridged.isEmpty()) {
                    modelName = bridged.value("model").toString();
                    serial = bridged.value("serial").toString();
                    revision = bridged.value("firmware").toString();
                    vendor.clear();
                }
            }
        }
        if (bridge.chip != UsbBridge::Chip::None) {
            QString link = QString("%1 · %2 bridge").arg(bridge.usb, bridge.name);
            // A 10 Gb/s enclosure on a USB 2 port or cable crawls.
            if (bridge.maxMbps > 0 && bridge.mbps > 0 && bridge.mbps < 5000)
                link += tr(" · the bridge can do %1 Gb/s: try another cable or a USB 3 port").arg(bridge.maxMbps / 1000);
            d["link"] = link;
        } else if (bridge.mbps > 0) {
            d["link"] = UsbBridge::linkText(bridge);
        }
        Flash::Info flash;
        if (!isNvme && !isAta && bridge.chip == UsbBridge::Chip::None)
            flash = Flash::describe(sysBlock, drive.value("Removable").toBool(), size);
        const bool isFlash = flash.type != Flash::Type::None;
        const bool nvmeData = isNvme || !bridged.isEmpty();
        const Health::Kind kind = nvmeData ? Health::Kind::Nvme : rotation != 0 ? Health::Kind::Hdd : Health::Kind::Ssd;

        QStringList mp = usefulMounts(mounts.value(path));
        mp.removeDuplicates();
        std::sort(mp.begin(), mp.end(), [](const QString &a, const QString &b) { return a.size() < b.size(); });

        d["path"] = path;
        d["model"] = isFlash && !flash.model.isEmpty() ? flash.model : QString(vendor + ' ' + modelName).trimmed();
        d["serial"] = serial;
        d["firmware"] = revision;
        d["size"] = Health::capacityText(size);
        d["device"] = device;
        d["mounts"] = mp;
        d["mountText"] = mp.isEmpty() ? device : mp.join("  ");
        // The drive buttons have room for about eight characters: a short
        // mount point like / or /home, otherwise the device name.
        d["shortMount"] = !mp.isEmpty() && mp.first().size() <= 8 ? mp.first() : QFileInfo(device).fileName();
        // A stick's mount point ends in its label, which says more than sdb.
        if (isFlash && !mp.isEmpty() && !QFileInfo(mp.first()).fileName().isEmpty() && QFileInfo(mp.first()).fileName().size() <= 8)
            d["shortMount"] = QFileInfo(mp.first()).fileName();
        d["rotation"] = isFlash ? tr("---- (flash)") : rotation == 0 ? QStringLiteral("---- (SSD)")
                      : rotation < 0  ? tr("Unknown") : QString("%1 RPM").arg(rotation);
        d["kind"] = nvmeData ? "nvme" : isAta ? "ata" : isFlash ? "flash" : "none";
        d["removable"] = drive.value("Removable").toBool();

        QStringList features;
        const QString trim = readFile(sysBlock + "/queue/discard_max_bytes");
        const bool hasTrim = !trim.isEmpty() && trim != "0";
        QString interface, transfer, standard = "----";
        int temperature = -1, life = -1, warnTemp = 0, critTemp = 0;
        QString status = "unknown", powerOnHours = "----", powerOnCount = "----",
                hostReads = "----", hostWrites = "----";
        QVariantList table;

        if (nvmeData) {
          QVariantMap a;
          QStringList warnings;
          int kelvin = 0;
          quint64 hours = 0;
          if (isNvme) {
            const auto nvme = it.value().value(NvmeIface);
            interface = "NVM Express";
            standard = "NVM Express " + nvme.value("NVMeRevision").toString();
            const QString pci = sysBlock + "/device/device/";
            const QString now = pcieText(readFile(pci + "current_link_speed"), readFile(pci + "current_link_width"));
            const QString max = pcieText(readFile(pci + "max_link_speed"), readFile(pci + "max_link_width"));
            transfer = now.isEmpty() ? QString() : now + " | " + max;
            const auto link = pcieLink(QFileInfo(sysBlock + "/device/device").canonicalFilePath());
            d["link"] = link.first;
            d["linkSupported"] = link.second;
            features << "S.M.A.R.T.";
            if (hasTrim) features << "TRIM";
            if (readFile(sysBlock + "/queue/write_cache") == "write back") features << "VolatileWriteCache";

            a = nvmeAttributes(path);
            warnings = nvme.value("SmartCriticalWarning").toStringList();
            kelvin = nvme.value("SmartTemperature").toInt();
            hours = nvme.value("SmartPowerOnHours").toULongLong();
          } else {
            a = bridged;
            interface = "USB (NVM Express)";
            standard = "NVM Express " + a.value("nvmeRevision").toString();
            transfer = bridge.usb;
            features << "S.M.A.R.T.";
            if (a.value("trim").toBool()) features << "TRIM";
            if (a.value("writeCache").toBool()) features << "VolatileWriteCache";
            warnings = a.value("warnings").toStringList();
            kelvin = a.value("temperature").toInt();
            hours = a.value("powerOnHours").toULongLong();
          }
            temperature = kelvin > 0 ? kelvin - 273 : -1;
            if (!a.isEmpty()) {
                const auto u = [&](const char *key) { return a.value(key).toULongLong(); };
                warnTemp = u("wctemp") > 273 ? int(u("wctemp")) - 273 : 0;
                critTemp = u("cctemp") > 273 ? int(u("cctemp")) - 273 : 0;
                const int used = int(u("percent_used"));
                life = qMax(0, 100 - used);
                status = Health::nvmeStatus(warnings, int(u("avail_spare")), int(u("spare_thresh")), u("media_errors"), life);
                hostReads = Health::totalText(double(u("total_data_read")));
                hostWrites = Health::totalText(double(u("total_data_written")));
                powerOnHours = QString("%1 h").arg(QLocale().toString(hours));
                powerOnCount = QLocale().toString(u("power_cycles"));
                const QLocale l;
                const QString warn = warnings.isEmpty() ? "good" : "bad";
                table << row("01", "Critical Warning", {}, {}, {}, warnings.isEmpty() ? "0" : warnings.join(", "), warn)
                      << row("02", "Composite Temperature", {}, {}, {}, temperature > 0 ? QString("%1 °C").arg(temperature) : "----",
                             Health::temperatureStatus(temperature, kind, warnTemp, critTemp))
                      << row("03", "Available Spare", {}, {}, {}, QString("%1 %").arg(u("avail_spare")),
                             u("avail_spare") < u("spare_thresh") ? "bad" : "good")
                      << row("04", "Available Spare Threshold", {}, {}, {}, QString("%1 %").arg(u("spare_thresh")), "good")
                      << row("05", "Percentage Used", {}, {}, {}, QString("%1 %").arg(used), used >= 90 ? "caution" : "good")
                      << row("06", "Data Units Read", {}, {}, {}, l.toString(u("total_data_read") / 512000), "good")
                      << row("07", "Data Units Written", {}, {}, {}, l.toString(u("total_data_written") / 512000), "good")
                      << row("0A", "Controller Busy Time", {}, {}, {}, l.toString(u("ctrl_busy_time")), "good")
                      << row("0B", "Power Cycles", {}, {}, {}, l.toString(u("power_cycles")), "good")
                      << row("0C", "Power On Hours", {}, {}, {}, l.toString(hours), "good")
                      << row("0D", "Unsafe Shutdowns", {}, {}, {}, l.toString(u("unsafe_shutdowns")), "good")
                      << row("0E", "Media and Data Integrity Errors", {}, {}, {}, l.toString(u("media_errors")),
                             u("media_errors") ? "caution" : "good")
                      << row("0F", "Number of Error Information Log Entries", {}, {}, {}, l.toString(u("num_err_log_entries")), "good");
            }
        } else if (isAta) {
            const auto ata = it.value().value(AtaIface);
            interface = bus == "usb" ? "USB (Serial ATA)" : "Serial ATA";
            // The SATA link this disk sits on: /sys/block/sda resolves through
            // .../ataN/..., and /sys/class/ata_link/linkN has its speed.
            const auto m = QRegularExpression("/ata(\\d+)/").match(QFileInfo(sysBlock).canonicalFilePath());
            if (m.hasMatch()) {
                const QString link = "/sys/class/ata_link/link" + m.captured(1) + "/";
                // The kernel tells the negotiated speed but not what the
                // drive could do, so only the current mode is shown.
                QString spd = readFile(link + "sata_spd");
                transfer = sataText(spd);
                spd.replace("Gbps", "Gb/s");
                if (!transfer.isEmpty())
                    d["link"] = QString("%1 now (%2, ≈ %3 MB/s)").arg(spd,
                        spd.startsWith("6") ? "SATA III" : spd.startsWith("3") ? "SATA II" : "SATA I",
                        spd.startsWith("6") ? "600" : spd.startsWith("3") ? "300" : "150");
            }
            if (transfer.isEmpty())
                transfer = bridge.usb;   // an external disk: the USB link is what limits it
            if (ata.value("SmartSupported").toBool()) features << "S.M.A.R.T.";
            if (ata.value("ApmSupported").toBool()) features << "APM";
            if (ata.value("AamSupported").toBool()) features << "AAM";
            if (readFile(sysBlock + "/device/queue_depth").toInt() > 1) features << "NCQ";
            if (hasTrim) features << "TRIM";
            if (ata.value("WriteCacheSupported").toBool()) features << "VolatileWriteCache";

            const double kelvin = ata.value("SmartTemperature").toDouble();
            temperature = kelvin > 0 ? qRound(kelvin - 273.15) : -1;
            const auto attributes = ata.value("SmartEnabled").toBool() ? ataAttributes(path) : QList<Health::AtaAttribute>{};
            status = Health::ataStatus(attributes, ata.value("SmartFailing").toBool(), kind == Health::Kind::Ssd);
            if (kind == Health::Kind::Ssd)
                life = Health::ataLife(attributes);
            const quint64 seconds = ata.value("SmartPowerOnSeconds").toULongLong();
            if (seconds > 0)
                powerOnHours = QString("%1 h").arg(QLocale().toString(seconds / 3600));
            for (const auto &a : attributes) {
                if (a.id == 12) powerOnCount = QLocale().toString(Health::rawValue(a));
                if (a.id == 241 && a.unit == 7) hostWrites = Health::rawText(a);
                if (a.id == 242 && a.unit == 7) hostReads = Health::rawText(a);
                table << row(QString("%1").arg(a.id, 2, 16, QChar('0')).toUpper(), Health::attributeName(a.id, a.name),
                             a.value, a.worst, a.threshold, Health::rawText(a), Health::attributeStatus(a));
            }
        } else if (isFlash) {
            interface = flash.interface;
            standard = flash.standard.isEmpty() ? standard : flash.standard;
            transfer = flash.transfer;
            features = flash.features;
            status = flash.health;
            if (!flash.link.isEmpty())
                d["link"] = flash.link;
            QList<Flash::Row> rows = flash.rows;
            for (const auto &v : volumes.value(path)) {
                const auto m = v.toMap();
                const quint64 bytes = m.value("size").toULongLong();
                QStringList text{m.value("type").toString(), bytes >= 1000000000 ? Health::capacityText(bytes) : QString("%1 MB").arg(bytes / 1000000)};
                const QString at = m.value("mount").toString();
                if (const QStorageInfo space(at); !at.isEmpty() && space.isValid() && space.bytesTotal() > 0)
                    text << tr("%1 free (%2 % used)").arg(Health::capacityText(space.bytesAvailable()))
                                .arg(qRound(100.0 * (space.bytesTotal() - space.bytesFree()) / space.bytesTotal()));
                else if (at.isEmpty())
                    text << tr("not mounted");
                const QString label = m.value("label").toString(), name = QFileInfo(m.value("device").toString()).fileName();
                rows << Flash::Row{tr("Volume %1").arg(label.isEmpty() ? name : label + " (" + name + ")"), text.join(" · "), "good"};
            }
            rows << Flash::activity(sysBlock);
            for (int i = 0; i < rows.size(); ++i)
                table << row(QString("%1").arg(i + 1, 2, 10, QChar('0')), rows.at(i).name, {}, {}, {}, rows.at(i).value, rows.at(i).status);
        } else {
            interface = bus == "usb" ? (bridge.chip != UsbBridge::Chip::None ? "USB (NVM Express)" : "USB") : tr("Unknown");
            transfer = bridge.usb;
        }

        const Hardware::Identity identity{bridged.value("vid").toInt(), bridged.value("ssvid").toInt(),
                                          bridged.value("nqn").toString(), bridged.value("hmbMb").toInt()};
        auto hardware = Hardware::describe(modelName, revision, sysBlock, isNvme, kind != Health::Kind::Hdd, size, identity).toMap();
        // Everything a suggestion for the database needs, and nothing that
        // identifies the user's drive (no serial number).
        hardware["suggestUrl"] = QString("https://github.com/kupecjan1980-pixel/linuxdiskinfo/issues/new?title=%1&body=%2")
            .arg(QString(QUrl::toPercentEncoding("Drive database: " + modelName)),
                 QString(QUrl::toPercentEncoding(QString("Model: %1\nFirmware: %2\nCapacity: %3\nInterface: %4\nController: %5\n\n"
                                                         "What it is built from (controller, DRAM, NAND), with a source:\n")
                     .arg(modelName, revision, Health::capacityText(size),
                          interface, hardware.value("controller").toString()))));
        if (isFlash)
            hardware = {{"known", true}, {"product", flash.product}, {"notes", flash.notes}};
        d["hardware"] = hardware;
        d["interface"] = interface;
        d["transfer"] = transfer.isEmpty() ? QStringLiteral("----") : transfer;
        d["standard"] = standard;
        d["features"] = features.join(", ");
        d["temperature"] = temperature;
        d["temperatureStatus"] = Health::temperatureStatus(temperature, kind, warnTemp, critTemp);
        d["health"] = status;
        d["life"] = life;
        d["powerOnHours"] = powerOnHours;
        d["powerOnCount"] = powerOnCount;
        d["hostReads"] = hostReads;
        d["hostWrites"] = hostWrites;
        d["attributes"] = table;
        d["sortKey"] = drive.value("SortKey").toString();
        found << d;
    }
    std::sort(found.begin(), found.end(), [](const QVariantMap &a, const QVariantMap &b) {
        return a.value("sortKey").toString() < b.value("sortKey").toString();
    });

    // An enclosure plugged in while the helper runs is read right away; one
    // that went takes its data along (another drive may get its name).
    const bool appeared = std::any_of(bridgeDevices.cbegin(), bridgeDevices.cend(), [this](const QString &device) {
        return !m_bridgeDevices.contains(device) && !m_bridgeData.contains(device);
    });
    m_bridgeData.removeIf([&](const std::pair<const QString &, QVariantMap &> &i) { return !bridgeDevices.contains(i.first); });
    m_bridgeFailed.removeIf([&](const QString &device) { return !bridgeDevices.contains(device); });
    m_bridgeDevices = bridgeDevices;
    m_disks.clear();
    for (const auto &d : found)
        m_disks << d;
    m_error = m_disks.isEmpty() ? tr("udisks reports no drives.") : QString();
    m_updated = QLocale().toString(QTime::currentTime(), QLocale::ShortFormat);
    if (m_current >= m_disks.size())
        m_current = 0;
    emit changed();
    emit currentChanged();
    if (appeared && !m_helperFailed && (m_helper || UsbBridge::isSetUp()))
        readBridges();
}
