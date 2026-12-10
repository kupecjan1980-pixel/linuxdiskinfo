#include "hardware.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>

namespace Hardware {

QVariantMap Info::toMap() const {
    return {{"product", product}, {"controller", controller}, {"dram", dram},
            {"nand", nand}, {"cache", cache}, {"notes", notes}};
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

Info fromDatabase(const QString &model, const QString &firmware, const QByteArray &catalog) {
    QByteArray json = catalog;
    if (json.isEmpty()) {
        // The built-in database, or the one the updater fetched from GitHub
        // when that one is newer.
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
    }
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
        break;
    }
    return info;
}

Info describe(const QString &model, const QString &firmware, const QString &sysBlock, bool nvme) {
    Info info = fromDatabase(model, firmware);
    if (!nvme)
        return info;

    // /sys/block/nvme0n1/device is the controller (nvme0); its device link is
    // the PCI function with the IDs.
    const QString controller = QFileInfo(sysBlock + "/device").canonicalFilePath();
    const QString pci = controller + "/device/";
    const auto names = pciNames(readFile(pci + "vendor"), readFile(pci + "device"));
    const Info byPci = fromPci(names.first, names.second);
    // The PCI name is read from the drive itself, so it beats the model
    // database for the controller; the database knows the marketing name.
    if (!byPci.controller.isEmpty())
        info.controller = byPci.controller;
    if (info.product.isEmpty())
        info.product = byPci.product;
    // The kernel only offers the hmb switch to drives that asked for host
    // memory, and only drives without their own DRAM ask.
    if (QFileInfo::exists(controller + "/hmb"))
        info.dram = QStringLiteral("None (HMB)");
    else if (info.dram.isEmpty())
        info.dram = byPci.dram;
    return info;
}

} // namespace Hardware
