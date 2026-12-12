#include "usbbridge.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <scsi/sg.h>
#include <cstdlib>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace UsbBridge {

static QString readFile(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

// USB IDs from smartmontools' drive database. Only the JMicron protocol is
// confirmed on real hardware here; the other two follow smartmontools.
static Info chipFor(const QString &vid, const QString &pid) {
    const QString id = vid.toLower() + ":" + pid.toLower();
    if (id == "152d:0583" || id == "152d:0562") return {Chip::JMicron, "JMicron JMS583", {}, 10000};
    if (id == "174c:2362") return {Chip::ASMedia, "ASMedia ASM2362", {}, 10000};
    if (id == "174c:2364") return {Chip::ASMedia, "ASMedia ASM2364", {}, 20000};
    if (id == "0bda:9210") return {Chip::Realtek, "Realtek RTL9210", {}, 10000};
    if (id == "0bda:9220") return {Chip::Realtek, "Realtek RTL9220", {}, 0};
    return {};
}

QString speedText(const QString &mbps) {
    const int m = mbps.toInt();
    if (m >= 20000) return "USB 3.2 Gen 2x2 (20 Gb/s)";
    if (m >= 10000) return "USB 3.2 Gen 2 (10 Gb/s)";
    if (m >= 5000) return "USB 3.2 Gen 1 (5 Gb/s)";
    if (m >= 480) return "USB 2.0 (480 Mb/s)";
    return m > 0 ? QString("USB (%1 Mb/s)").arg(m) : QString("USB");
}

QString shortSpeed(int mbps) {
    return mbps >= 1000 ? QString("%1 Gb/s").arg(mbps / 1000) : mbps > 0 ? QString("%1 Mb/s").arg(mbps) : QString();
}

QString linkText(const Info &info) {
    if (info.mbps <= 0)
        return info.usb;
    // What gets through in practice, after USB's own overhead.
    const int m = info.mbps, usable = m >= 20000 ? 2000 : m >= 10000 ? 1000 : m >= 5000 ? 450 : m >= 480 ? 40 : qMax(1, m / 12);
    QString text = QCoreApplication::translate("UsbBridge", "%1 · about %2 MB/s at most").arg(info.usb).arg(usable);
    // A USB 3 device says 2.10 when it had to fall back to USB 2.
    if (m == 480 && info.version > 2.05)
        text += QCoreApplication::translate("UsbBridge", " · may be faster in a USB 3 port");
    return text;
}

Info detect(const QString &sysBlock) {
    // /sys/block/sdb/device resolves to …/usb2/2-1/2-1:1.0/host6/target6:0:0/6:0:0:0;
    // the interface (2-1:1.0) has the driver, its parent the IDs and speed.
    QString dir = QFileInfo(sysBlock + "/device").canonicalFilePath();
    if (!dir.contains("/usb"))
        return {};
    static const QRegularExpression iface("^\\d+-[\\d.]+:\\d+\\.\\d+$");
    QString driver;
    for (int i = 0; i < 12 && dir.size() > 5; ++i, dir = QFileInfo(dir).path()) {
        const QString name = QFileInfo(dir).fileName();
        if (iface.match(name).hasMatch())
            driver = QFileInfo(QFileInfo(dir + "/driver").canonicalFilePath()).fileName();
        if (QFile::exists(dir + "/idVendor")) {
            Info info = chipFor(readFile(dir + "/idVendor"), readFile(dir + "/idProduct"));
            info.mbps = readFile(dir + "/speed").toInt();
            info.version = readFile(dir + "/version").trimmed().toDouble();
            info.usb = speedText(readFile(dir + "/speed")) + (driver == "uas" ? " · UASP" : driver.isEmpty() ? "" : " · BOT");
            return info;
        }
    }
    return {};
}

static bool sgio(int fd, const unsigned char *cdb, int cdbLen, int direction, void *buf, unsigned size, QString &error) {
    unsigned char sense[32] = {};
    sg_io_hdr_t h{};
    h.interface_id = 'S';
    h.cmd_len = cdbLen;
    h.cmdp = const_cast<unsigned char *>(cdb);
    h.dxfer_direction = direction;
    h.dxferp = buf;
    h.dxfer_len = size;
    h.sbp = sense;
    h.mx_sb_len = sizeof(sense);
    h.timeout = 10000;
    if (ioctl(fd, SG_IO, &h) < 0) {
        error = QString::fromLocal8Bit(strerror(errno));
        return false;
    }
    if ((h.info & SG_INFO_OK_MASK) != SG_INFO_OK) {
        error = QString("the bridge refused the command (SCSI status %1, sense %2/%3/%4)")
                    .arg(h.status).arg(sense[2] & 0x0f, 0, 16).arg(sense[12], 2, 16, QChar('0')).arg(sense[13], 2, 16, QChar('0'));
        return false;
    }
    return true;
}

static void be24(unsigned char *p, unsigned v) { p[0] = v >> 16; p[1] = v >> 8; p[2] = v; }
static void le32(unsigned char *p, quint32 v) { for (int i = 0; i < 4; ++i) p[i] = v >> (8 * i); }
static quint32 getLe32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | quint32(p[3]) << 24; }

struct Admin { unsigned char opcode; quint32 nsid, cdw10; unsigned size; };

// JMicron: three commands under opcode 0xA1. The first sends a 512-byte
// packet with the NVMe command (marked "NVME"), the second moves the data,
// the third returns the completion.
static bool jmicron(int fd, const Admin &c, QByteArray &out, QString &error) {
    const quint32 signature = 0x454d564e;
    unsigned char cdb[12] = {0xa1, 0x80};
    be24(cdb + 3, 512);
    unsigned char packet[512] = {};
    le32(packet, signature);
    le32(packet + 8, c.opcode);
    le32(packet + 12, c.nsid);
    le32(packet + 48, c.cdw10);
    if (!sgio(fd, cdb, 12, SG_DXFER_TO_DEV, packet, 512, error))
        return false;
    out = QByteArray(c.size, '\0');
    unsigned char data[12] = {0xa1, 0x80 | 0x2};
    be24(data + 3, c.size);
    if (!sgio(fd, data, 12, SG_DXFER_FROM_DEV, out.data(), c.size, error))
        return false;
    unsigned char reply[512] = {};
    unsigned char resp[12] = {0xa1, 0x80 | 0xf};
    be24(resp + 3, 512);
    if (!sgio(fd, resp, 12, SG_DXFER_FROM_DEV, reply, 512, error))
        return false;
    if (getLe32(reply) != signature) {
        error = "the bridge gave an unexpected answer";
        return false;
    }
    if (const quint32 status = getLe32(reply + 20) >> 17) {
        error = QString("the drive rejected the command (status 0x%1)").arg(status, 0, 16);
        return false;
    }
    return true;
}

// ASMedia: one command, 0xE6, with the NVMe opcode and CDW10 inside.
static bool asmedia(int fd, const Admin &c, QByteArray &out, QString &error) {
    const unsigned hi = c.cdw10 >> 16;
    unsigned char cdb[16] = {0xe6, c.opcode, 0, (unsigned char)c.cdw10, 0, 0, (unsigned char)(hi >> 8), (unsigned char)hi};
    out = QByteArray(c.size, '\0');
    return sgio(fd, cdb, 16, SG_DXFER_FROM_DEV, out.data(), c.size, error);
}

// Realtek: one command, 0xE4; it returns at most 512 bytes of a log page.
static bool realtek(int fd, const Admin &c, QByteArray &out, QString &error) {
    const unsigned size = c.opcode == 0x02 ? qMin(c.size, 512u) : c.size;
    unsigned char cdb[16] = {0xe4, (unsigned char)size, (unsigned char)(size >> 8), c.opcode, (unsigned char)c.cdw10};
    out = QByteArray(c.size, '\0');
    return sgio(fd, cdb, 16, SG_DXFER_FROM_DEV, out.data(), size, error);
}

// Enclosures put an idle drive to sleep (a JMS583 after about ten minutes),
// and the pass-through commands do not wake it: they hang until the kernel
// resets the enclosure, every time. An ordinary read does wake it; past the
// page cache, or it would never reach the drive.
static bool wake(const QString &device) {
    const int fd = open(QFile::encodeName(device).constData(), O_RDONLY | O_DIRECT | O_CLOEXEC);
    void *buffer = nullptr;
    const bool ok = fd >= 0 && posix_memalign(&buffer, 4096, 4096) == 0 && pread(fd, buffer, 4096, 0) == 4096;
    const int error = errno;
    free(buffer);
    if (fd >= 0)
        close(fd);
    errno = error;
    return ok;
}

Raw read(const QString &device, Chip chip) {
    Raw raw;
    const int fd = open(QFile::encodeName(device).constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        raw.error = QString::fromLocal8Bit(strerror(errno));
        return raw;
    }
    // One program at a time: JMicron's three steps must not be mixed with
    // another's.
    flock(fd, LOCK_EX);
    if (!wake(device)) {
        raw.error = QString("the drive does not answer (%1)").arg(QString::fromLocal8Bit(strerror(errno)));
        close(fd);
        return raw;
    }
    auto run = [&](const Admin &c, QByteArray &out) {
        switch (chip) {
        case Chip::JMicron: return jmicron(fd, c, out, raw.error);
        case Chip::ASMedia: return asmedia(fd, c, out, raw.error);
        case Chip::Realtek: return realtek(fd, c, out, raw.error);
        case Chip::None: break;
        }
        raw.error = "not a known USB-to-NVMe bridge";
        return false;
    };
    // Identify Controller (CNS 1), then the SMART / Health log (page 2) for
    // all namespaces, 128 dwords.
    if (run({0x06, 0, 1, 4096}, raw.identify))
        run({0x02, 0xffffffff, 0x02 | (127u << 16), 512}, raw.smart);
    close(fd);
    if (!raw.error.isEmpty())
        raw.identify.clear(), raw.smart.clear();
    return raw;
}

static quint64 le(const QByteArray &b, int offset, int bytes) {
    quint64 v = 0;
    for (int i = bytes - 1; i >= 0; --i)
        v = v << 8 | quint8(b.at(offset + i));
    return v;
}

static QString ascii(const QByteArray &b, int offset, int size) {
    return QString::fromLatin1(b.mid(offset, size)).trimmed();
}

QVariantMap parse(const QByteArray &id, const QByteArray &s) {
    if (id.size() < 4096 || s.size() < 512)
        return {};
    const QString model = ascii(id, 24, 40);
    // A bridge that answered with zeros or garbage has no printable model.
    static const QRegularExpression printable("^[\\x20-\\x7e]+$");
    if (model.isEmpty() || !printable.match(model).hasMatch())
        return {};
    // 128-bit counters; the low 64 bits are plenty.
    auto u128 = [&](int offset) { return le(s, offset, 8); };
    QStringList warnings;
    const int cw = quint8(s.at(0));
    static const char *names[] = {"spare", "temperature", "degraded", "readonly", "volatile_mem", "pmr_readonly"};
    for (int bit = 0; bit < 6; ++bit)
        if (cw & (1 << bit))
            warnings << names[bit];
    const quint32 ver = quint32(le(id, 80, 4));
    QString revision = ver ? QString("%1.%2").arg(ver >> 16).arg((ver >> 8) & 0xff) : QString();
    if (ver & 0xff)
        revision += QString(".%1").arg(ver & 0xff);
    return {
        {"model", model},
        {"serial", ascii(id, 4, 20)},
        {"firmware", ascii(id, 64, 8)},
        {"nvmeRevision", revision},
        // What tells the controller (Hardware::fromIdentity): PCI vendor and
        // subsystem vendor IDs, the subsystem name, and how much host memory
        // the drive would like (4 KiB units; only DRAM-less drives ask).
        {"vid", int(le(id, 0, 2))},
        {"ssvid", int(le(id, 2, 2))},
        {"nqn", QString::fromLatin1(id.mid(768, 256).constData()).trimmed()},
        {"hmbMb", int(le(id, 272, 4) / 256)},
        {"warnings", warnings},
        {"temperature", le(s, 1, 2)},
        {"powerOnHours", u128(128)},
        {"trim", bool(le(id, 520, 2) & 0x4)},
        {"writeCache", bool(quint8(id.at(525)) & 0x1)},
        {"wctemp", le(id, 266, 2)},
        {"cctemp", le(id, 268, 2)},
        {"avail_spare", quint8(s.at(3))},
        {"spare_thresh", quint8(s.at(4))},
        {"percent_used", quint8(s.at(5))},
        // Data units are thousands of 512-byte blocks; udisks gives bytes.
        {"total_data_read", u128(32) * 512000},
        {"total_data_written", u128(48) * 512000},
        {"ctrl_busy_time", u128(96)},
        {"power_cycles", u128(112)},
        {"unsafe_shutdowns", u128(144)},
        {"media_errors", u128(160)},
        {"num_err_log_entries", u128(176)},
    };
}

int helper() {
    static const QRegularExpression wholeDisk("^/dev/sd[a-z]{1,2}$");
    char line[256];
    while (fgets(line, sizeof line, stdin)) {
        const QString device = QString::fromLocal8Bit(line).trimmed();
        QJsonObject answer{{"device", device}};
        const Info info = wholeDisk.match(device).hasMatch() ? detect("/sys/block/" + device.mid(5)) : Info{};
        if (info.chip == Chip::None) {
            answer["error"] = "not a USB disk behind a known USB-to-NVMe bridge";
        } else {
            const Raw raw = read(device, info.chip);
            if (raw.error.isEmpty()) {
                answer["identify"] = QString::fromLatin1(raw.identify.toBase64());
                answer["smart"] = QString::fromLatin1(raw.smart.toBase64());
            } else {
                answer["error"] = raw.error;
            }
        }
        const QByteArray out = QJsonDocument(answer).toJson(QJsonDocument::Compact) + "\n";
        fwrite(out.constData(), 1, out.size(), stdout);
        fflush(stdout);
    }
    return 0;
}

const char *const HelperPath = "/usr/local/libexec/linuxdiskinfo-bridge2";
// The helper of 0.2.5 to 0.2.7, which did not wake sleeping drives.
static const char *const OldHelperPath = "/usr/local/libexec/linuxdiskinfo-bridge";
static const char *const RulePath = "/etc/polkit-1/rules.d/49-linuxdiskinfo.rules";

bool isSetUp() {
    struct stat st;
    return stat(HelperPath, &st) == 0 && S_ISREG(st.st_mode) && st.st_uid == 0 && !(st.st_mode & (S_IWGRP | S_IWOTH))
        && access(HelperPath, X_OK) == 0;
}

// Written beside the target and renamed over it, so there is never half a file.
static bool install(const QByteArray &data, const QString &path, mode_t mode) {
    if (!QDir().mkpath(QFileInfo(path).path()))
        return false;
    const QByteArray target = QFile::encodeName(path), temp = target + ".new";
    unlink(temp.constData());
    const int fd = open(temp.constData(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0)
        return false;
    QFile f;
    bool ok = f.open(fd, QIODevice::WriteOnly, QFileDevice::AutoCloseHandle) && f.write(data) == data.size() && f.flush()
        && fchmod(fd, mode) == 0 && fsync(fd) == 0;
    f.close();
    ok = ok && rename(temp.constData(), target.constData()) == 0;
    if (!ok)
        unlink(temp.constData());
    return ok;
}

int setup() {
    umask(022);
    QFile self("/proc/self/exe");
    const QByteArray program = self.open(QIODevice::ReadOnly) ? self.readAll() : QByteArray();
    // On Fedora Atomic /usr/local is a link to /var/usrlocal, and polkit may
    // see either name.
    QDir().mkpath(QFileInfo(HelperPath).path());
    const QString real = QFileInfo(QFileInfo(HelperPath).path()).canonicalFilePath() + "/" + QFileInfo(HelperPath).fileName();
    const QByteArray rule = QString(R"(// Written by LinuxDiskInfo: reads the S.M.A.R.T. data of NVMe drives in USB
// enclosures without a password. Undo: linuxdiskinfo usb-access --remove
polkit.addRule(function(action, subject) {
    var programs = ["%1", "%2"];
    if (action.id == "org.freedesktop.policykit.exec" && subject.local && subject.active &&
        programs.indexOf(action.lookup("program")) >= 0 &&
        programs.some(function(p) { return action.lookup("command_line") == p + " bridge-helper"; }))
        return polkit.Result.YES;
});
)").arg(QString(HelperPath), real).toUtf8();
    // The rule first: the app takes the program being there as "set up".
    if (program.isEmpty() || !install(rule, RulePath, 0644) || !install(program, HelperPath, 0755))
        fprintf(stderr, "linuxdiskinfo: could not set up %s: %s\n", HelperPath, strerror(errno));
    else
        unlink(OldHelperPath);
    return helper();   // (reading works this time either way)
}

int remove() {
    bool ok = true;
    for (const char *path : {HelperPath, OldHelperPath, RulePath})
        ok = (unlink(path) == 0 || errno == ENOENT) && ok;
    return ok ? 0 : 1;
}

}
