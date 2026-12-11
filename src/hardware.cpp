#include "hardware.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

namespace Hardware {

QVariantMap Info::toMap() const {
    return {{"product", product}, {"controller", controller}, {"dram", dram}, {"nand", nand},
            {"cache", cache}, {"chip", chip}, {"notes", notes}, {"known", known}, {"reported", reported}};
}

static QString readFile(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

QPair<QString, QString> pciNames(const QString &vendorId, const QString &deviceId, const QString &idsFile) {
    const QString vendor = vendorId.toLower().remove("0x"), device = deviceId.toLower().remove("0x");
    QStringList files{idsFile};
    if (idsFile.isEmpty())
        files = {"/usr/share/hwdata/pci.ids", "/usr/share/misc/pci.ids", "/usr/share/pci.ids"};
    for (const auto &path : files) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        QString vendorName;
        bool inVendor = false;
        while (!f.atEnd()) {
            const QString line = QString::fromUtf8(f.readLine()).chopped(1);
            if (line.isEmpty() || line.startsWith('#'))
                continue;
            if (!line.startsWith('\t')) {
                if (inVendor)
                    break; // past our vendor without finding the device
                inVendor = line.startsWith(vendor + "  ");
                if (inVendor)
                    vendorName = line.mid(vendor.size() + 2);
            } else if (inVendor && !line.startsWith("\t\t") && line.startsWith('\t' + device + "  ")) {
                return {vendorName, line.mid(device.size() + 3)};
            }
        }
        if (!vendorName.isEmpty())
            return {vendorName, {}};
    }
    return {};
}

// Controller makers whose part numbers appear in pci.ids device names.
static QString controllerMaker(const QString &part) {
    if (QRegularExpression("^SM\\d").match(part).hasMatch()) return "Silicon Motion " + part;
    if (QRegularExpression("^(E\\d+|PS50\\d\\d)").match(part).hasMatch()) return "Phison " + part;
    if (QRegularExpression("^IG\\d").match(part).hasMatch()) return "InnoGrit " + part;
    if (QRegularExpression("^MAP\\d").match(part).hasMatch()) return "Maxio " + part;
    if (QRegularExpression("^RTS\\d").match(part).hasMatch()) return "Realtek " + part;
    return {};
}

Info fromPci(const QString &vendorName, const QString &pciName) {
    Info info;
    if (pciName.isEmpty())
        return info;
    QString name = pciName;
    if (name.contains("(DRAM-less)")) {
        info.dram = QStringLiteral("None (DRAM-less)");
        name.remove("(DRAM-less)");
    }
    name = name.simplified();

    // "NV2 NVMe SSD [SM2267XT]": the bracket names the controller.
    const auto bracket = QRegularExpression("\\[([^\\]]+)\\]").match(name);
    const QString fromBracket = bracket.hasMatch() ? controllerMaker(bracket.captured(1)) : QString();
    if (!fromBracket.isEmpty()) {
        info.controller = fromBracket;
        info.product = name.left(bracket.capturedStart()).remove("NVMe SSD").simplified();
        if (!info.product.isEmpty())
            info.product = vendorName.section(' ', 0, 0) + ' ' + info.product;
        return info;
    }
    // "NVMe SSD Controller IG5216 [Shasta+]" under the controller maker itself.
    const auto part = QRegularExpression("\\b([A-Z]{2,4}\\d{3,4}[A-Z0-9]*)\\b").match(name);
    const QString maker = part.hasMatch() ? controllerMaker(part.captured(1)) : QString();
    if (!maker.isEmpty()) {
        info.controller = maker;
        if (bracket.hasMatch())
            info.controller += " (" + bracket.captured(1) + ")";
    } else if (name.contains("Controller", Qt::CaseInsensitive)) {
        QString vendor = vendorName;
        vendor.remove(QRegularExpression("\\b(Co\\.?|Ltd\\.?|Inc\\.?|Corporation|Corp\\.?|Technology|Electronics)\\b,?"));
        info.controller = vendor.simplified() + " " + name.remove("NVMe SSD Controller").simplified();
    }
    return info;
}

Info fromIdentity(const Identity &id, const QString &idsFile) {
    Info info;
    static const QHash<QString, QString> makers{{"1e4b", "Maxio"}, {"1dbe", "InnoGrit"}, {"126f", "Silicon Motion"},
                                                {"1987", "Phison"}, {"10ec", "Realtek"}};
    QString vendor = QString("%1").arg(id.vid, 4, 16, QChar('0')), chip;
    const auto maxio = QRegularExpression("com\\.maxio:nvme:(\\d{4})\\b").match(id.nqn);
    if (maxio.hasMatch()) {
        vendor = "1e4b";
        chip = maxio.captured(1);
    } else if (makers.contains(vendor) && id.ssvid != id.vid && id.ssvid > 0) {
        chip = QString("%1").arg(id.ssvid, 4, 16, QChar('0'));
    }
    if (!chip.isEmpty()) {
        const auto names = pciNames(vendor, chip, idsFile);
        info = fromPci(names.first, names.second);
        info.product.clear();
        if (info.controller.isEmpty() && maxio.hasMatch())
            info.controller = "Maxio MAP" + chip;
    }
    if (id.hmbMb > 0)
        info.dram = QString("None (DRAM-less) · asks for %1 MB of system RAM in an M.2 slot").arg(id.hmbMb);
    // At least whose controller it is.
    if (info.controller.isEmpty() && makers.contains(vendor))
        info.controller = makers.value(vendor) + " (the drive does not say which)";
    return info;
}

// The built-in database, or the one the updater fetched from GitHub when
// that one is newer.
static QByteArray database() {
    QByteArray json;
    QFile builtin(":/drives.json");
    if (builtin.open(QIODevice::ReadOnly))
        json = builtin.readAll();
    QFile cached(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/linuxdiskinfo/drives.json");
    if (cached.open(QIODevice::ReadOnly)) {
        const QByteArray fetched = cached.readAll();
        auto version = [](const QByteArray &j) { return QJsonDocument::fromJson(j).object().value("version").toInt(); };
        if (version(fetched) > version(json))
            json = fetched;
    }
    return json;
}

QString chipText(const QString &controller, const QByteArray &catalog) {
    if (controller.isEmpty())
        return {};
    const auto chips = QJsonDocument::fromJson(catalog.isEmpty() ? database() : catalog).object().value("controllers").toArray();
    const QLocale locale;
    for (const auto &v : chips) {
        const auto c = v.toObject();
        if (!QRegularExpression(c.value("match").toString(), QRegularExpression::CaseInsensitiveOption).match(controller).hasMatch())
            continue;
        QStringList parts;
        QString cores = QString("%1× %2").arg(c.value("cores").toInt()).arg(c.value("arch").toString());
        if (c.contains("mhz"))
            cores += QString(" %1 MHz").arg(locale.toString(c.value("mhz").toInt()));
        parts << cores;
        if (c.contains("nm"))
            parts << QString("%1 %2 nm").arg(c.value("foundry").toString()).arg(c.value("nm").toInt());
        if (c.contains("channels")) {
            QString ch = QString("%1 channels").arg(c.value("channels").toInt());
            if (c.contains("mts"))
                ch += QString(" %1 MT/s").arg(locale.toString(c.value("mts").toInt()));
            parts << ch;
        } else {
            parts << "foundry and channels not listed";
        }
        return parts.join(" · ");
    }
    return {};
}

Info fromDatabase(const QString &model, const QString &firmware, const QByteArray &catalog, quint64 bytes) {
    const QByteArray json = catalog.isEmpty() ? database() : catalog;
    Info info;
    const auto entries = QJsonDocument::fromJson(json).object().value("drives").toArray();
    for (const auto &v : entries) {
        const auto e = v.toObject();
        const QRegularExpression pattern(e.value("model").toString(), QRegularExpression::CaseInsensitiveOption);
        if (!pattern.match(model).hasMatch())
            continue;
        if (e.contains("firmware") &&
            !QRegularExpression(e.value("firmware").toString()).match(firmware).hasMatch())
            continue;
        info.product = e.value("product").toString();
        info.controller = e.value("controller").toString();
        info.dram = e.value("dram").toString();
        info.nand = e.value("nand").toString();
        info.cache = e.value("cache").toString();
        info.notes = e.value("notes").toString();
        info.known = true;
        // DRAM is usually fitted by capacity (1 GB per TB): take the size
        // listed for the nominal capacity nearest to this drive's.
        const auto sizes = e.value("dramSizes").toObject();
        double best = 0.1;
        for (auto it = sizes.begin(); it != sizes.end() && bytes > 0; ++it) {
            const double nominal = it.key().toDouble() * 1e9, off = qAbs(double(bytes) - nominal) / nominal;
            if (off < best) {
                best = off;
                info.dramSize = it.value().toString();
            }
        }
        info.dramSpeed = e.value("dramSpeed").toString();
        for (const auto &r : e.value("reported").toArray())
            info.reported << r.toString();
        break;
    }
    return info;
}

// "nvme nvme0: allocated 64 MiB host memory buffer" from this boot's kernel
// log, which the desktop user may read on Arch and Fedora; nothing when not.
QHash<QString, int> hostMemoryBuffers() {
    static QHash<QString, int> cache;
    static bool read = false;
    if (read)
        return cache;
    read = true;
    QProcess journal;
    journal.start("journalctl", {"-k", "-b", "-o", "cat", "--no-pager", "-g", "host memory buffer"});
    if (!journal.waitForFinished(3000))
        return cache;
    static const QRegularExpression line("nvme (nvme\\d+): allocated (\\d+) MiB host memory buffer");
    for (const auto &l : QString::fromUtf8(journal.readAllStandardOutput()).split('\n')) {
        const auto m = line.match(l);
        if (m.hasMatch())
            cache.insert(m.captured(1), m.captured(2).toInt());
    }
    return cache;
}

QString dramText(const Info &info) {
    if (info.dram.isEmpty())
        return {};
    if (info.dram.startsWith("None"))
        return info.dram;
    QStringList parts{info.dram};
    parts << (info.dramSize.isEmpty() ? QStringLiteral("size not published") : info.dramSize);
    if (!info.dramSpeed.isEmpty())
        parts << info.dramSpeed;
    return parts.join(" · ");
}

QString nandText(const Info &info, bool ssd) {
    if (info.nand.isEmpty())
        return ssd ? QStringLiteral("Not published") : QString();
    // "3D TLC" alone: the maker and the layer count are not public.
    if (!info.nand.contains("layer") && !info.nand.contains("varies", Qt::CaseInsensitive))
        return info.nand + " · maker and layers not published";
    return info.nand;
}

Info describe(const QString &model, const QString &firmware, const QString &sysBlock, bool nvme, bool ssd,
              quint64 bytes, const Identity &identity) {
    Info info = fromDatabase(model, firmware, {}, bytes);
    // Parts change under one model name, so what this very drive says beats
    // the database; only a bare maker's name does not.
    const auto fromDrive = [&info](const Info &own) {
        if (!own.controller.isEmpty() && (info.controller.isEmpty() || !own.controller.contains("does not say"))) {
            info.controller = own.controller;
            info.reported.removeAll("controller");
        }
        if (!own.dram.isEmpty()) {
            info.dram = own.dram;
            info.dramSize.clear();
            info.dramSpeed.clear();
            info.reported.removeAll("dram");
        }
    };
    if (!nvme)
        fromDrive(fromIdentity(identity));
    if (nvme) {
        // /sys/block/nvme0n1/device is the controller (nvme0); its device
        // link is the PCI function with the IDs.
        const QString controller = QFileInfo(sysBlock + "/device").canonicalFilePath();
        const QString pci = controller + "/device/";
        const auto names = pciNames(readFile(pci + "vendor"), readFile(pci + "device"));
        const Info byPci = fromPci(names.first, names.second);
        // The PCI name is read from the drive itself, so it beats the model
        // database for the controller; the database knows the marketing name.
        if (!byPci.controller.isEmpty()) {
            info.controller = byPci.controller;
            info.reported.removeAll("controller");
        }
        else
            fromDrive(fromIdentity({readFile(pci + "vendor").toInt(nullptr, 16), 0, readFile(controller + "/subsysnqn"), 0}));
        if (info.product.isEmpty())
            info.product = byPci.product;
        // The kernel only offers the hmb switch to drives that asked for
        // host memory, and only drives without their own DRAM ask.
        if (QFileInfo::exists(controller + "/hmb")) {
            const int mib = hostMemoryBuffers().value(QFileInfo(controller).fileName());
            info.dram = mib > 0 ? QString("None · borrows %1 MB of system RAM (HMB)").arg(mib)
                                : QStringLiteral("None · borrows system RAM (HMB)");
            info.dramSize.clear();
        } else if (info.dram.isEmpty()) {
            info.dram = byPci.dram;
        }
    }
    // A model nobody has entered yet: its own name, and the kind of drive.
    if (info.product.isEmpty() && !model.isEmpty()) {
        static const QRegularExpression m2("(22(?:30|42|60|80|110))(?!\\d)");
        const auto size = m2.match(model);
        info.product = model.simplified() + " · " + (size.hasMatch() && ssd ? "M.2 " + size.captured(1) + ", " : QString())
                     + (nvme || identity.vid ? "NVMe SSD" : ssd ? "SSD" : "hard disk");
    }
    info.chip = chipText(info.controller);
    info.dram = dramText(info);
    info.nand = nandText(info, ssd);
    // Values from SSD databases rather than the maker say so where they stand.
    if (info.reported.contains("controller") && !info.controller.isEmpty()) info.controller += " (reported)";
    if (info.reported.contains("nand") && !info.nand.isEmpty()) info.nand += " (reported)";
    if (info.reported.contains("dram") && !info.dram.isEmpty()) info.dram += " (reported)";
    if (!info.reported.isEmpty()) {
        QStringList names;
        for (const auto &r : std::as_const(info.reported))
            names << (r == "nand" ? QStringLiteral("NAND") : r == "dram" ? QStringLiteral("DRAM") : QStringLiteral("Controller"));
        if (names.size() > 1)
            names = QStringList{names.first(), names.mid(1).join(" and ").toLower()};
        const QString note = names.join(" and ") + (names.size() > 1 ? " are" : " is")
                           + " as reported for this model by SSD databases, not confirmed by the maker or a teardown.";
        info.notes = info.notes.isEmpty() ? note : info.notes + "\n\n" + note;
    }
    return info;
}

} // namespace Hardware
