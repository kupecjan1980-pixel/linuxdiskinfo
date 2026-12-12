#include "flash.h"

#include "hardware.h"
#include "health.h"
#include "usbbridge.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QRegularExpression>

namespace Flash {

static QString tr(const char *text) { return QCoreApplication::translate("Flash", text); }

static QString readFile(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).simplified() : QString();
}

static int number(const QString &hex) { return hex.toInt(nullptr, 0); }

// Manufacturer IDs as they are known from cards; the SD Association does not
// publish its list. SD and eMMC number them separately.
static QString sdMaker(int id) {
    static const QHash<int, QString> makers{
        {0x01, "Panasonic"}, {0x02, "Toshiba / Kioxia"}, {0x03, "SanDisk"}, {0x1b, "Samsung"}, {0x1d, "ADATA"},
        {0x27, "Phison"}, {0x28, "Lexar"}, {0x31, "Silicon Power"}, {0x41, "Kingston"}, {0x74, "Transcend"},
        {0x76, "Patriot"}, {0x82, "Sony"}, {0xad, "Longsys (Lexar)"}};
    return makers.value(id);
}

static QString emmcMaker(int id) {
    static const QHash<int, QString> makers{
        {0x11, "Toshiba / Kioxia"}, {0x13, "Micron"}, {0x15, "Samsung"}, {0x45, "SanDisk"}, {0x70, "Kingston"},
        {0x90, "SK hynix"}, {0x9b, "YMTC"}, {0xfe, "Micron"}};
    return makers.value(id);
}

QStringList sdClasses(const QString &ssr) {
    const QByteArray b = QByteArray::fromHex(ssr.toLatin1());
    if (b.size() < 64)
        return {};
    const auto at = [&](int i) { return int(uchar(b.at(i))); };
    QStringList out;
    static const int speed[] = {0, 2, 4, 6, 10};
    if (at(8) >= 1 && at(8) <= 4)
        out << QString("Class %1").arg(speed[at(8)]);
    const int uhs = at(14) >> 4, video = at(15), app = at(21) & 0x0f;
    if (uhs == 1 || uhs == 3)
        out << QString("UHS U%1").arg(uhs);
    if (video == 6 || video == 10 || video == 30 || video == 60 || video == 90)
        out << QString("V%1").arg(video);
    if (app == 1 || app == 2)
        out << QString("A%1").arg(app);
    return out;
}

QString sdVersion(const QString &scr) {
    const QByteArray b = QByteArray::fromHex(scr.toLatin1());
    if (b.size() < 8)
        return {};
    const int spec = uchar(b.at(0)) & 0x0f, b2 = uchar(b.at(2)), b3 = uchar(b.at(3));
    if (spec == 0) return "1.0";
    if (spec == 1) return "1.1";
    if (spec != 2) return {};
    const int specx = (b2 & 0x03) << 2 | b3 >> 6;
    if (specx >= 1 && specx <= 5) return QString("%1.x").arg(specx + 4);
    if (b2 & 0x04) return "4.x";
    return b2 & 0x80 ? "3.0" : "2.0";
}

QString emmcStatus(const QString &lifeTime, const QString &preEol) {
    int worst = 0;
    const auto parts = lifeTime.split(' ', Qt::SkipEmptyParts);
    for (const auto &p : parts)
        worst = qMax(worst, number(p));
    const int spare = number(preEol);
    if (worst == 0 && spare == 0)
        return "unknown";
    if (worst >= 0x0b || spare == 3)
        return "bad";
    return worst == 0x0a || spare == 2 ? "caution" : "good";
}

static QString cardFamily(quint64 bytes) {
    return bytes <= 2200000000ull ? "SDSC" : bytes <= 34500000000ull ? "SDHC" : bytes <= 2200000000000ull ? "SDXC" : "SDUC";
}

static QString sizeText(quint64 bytes) {
    return bytes >= 1048576 ? QString("%1 MB").arg(bytes / 1048576) : QString("%1 KB").arg(bytes / 1024);
}

static Info card(const QString &dev, bool emmc, quint64 bytes) {
    Info info;
    info.type = emmc ? Type::Emmc : Type::Sd;
    const int id = number(readFile(dev + "manfid"));
    const QString maker = emmc ? emmcMaker(id) : sdMaker(id), name = readFile(dev + "name"), date = readFile(dev + "date");
    info.model = (maker.section(" / ", 0, 0).section(" (", 0, 0) + ' ' + name).trimmed();
    info.interface = emmc ? "eMMC" : "SD";
    info.rows << Row{tr("Type"), emmc ? tr("eMMC (soldered flash)") : tr("%1 memory card").arg(cardFamily(bytes)), "good"};
    info.rows << Row{tr("Manufacturer"), maker.isEmpty() ? QString("ID 0x%1").arg(id, 2, 16, QChar('0'))
                                                        : QString("%1 (ID 0x%2)").arg(maker).arg(id, 2, 16, QChar('0')), "good"};
    if (!name.isEmpty()) info.rows << Row{tr("Product name in the card"), name, "good"};
    if (!date.isEmpty()) info.rows << Row{tr("Production date"), date, "good"};
    if (emmc) {
        static const QHash<int, QString> revisions{{5, "4.41"}, {6, "4.5"}, {7, "5.0"}, {8, "5.1"}};
        info.standard = QString("eMMC %1").arg(revisions.value(number(readFile(dev + "rev")))).trimmed();
        info.product = tr("%1 · eMMC").arg(info.model);
        const QString life = readFile(dev + "life_time"), eol = readFile(dev + "pre_eol_info");
        info.health = emmcStatus(life, eol);
        const auto used = life.split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < used.size() && i < 2; ++i) {
            const int v = number(used.at(i));
            if (v < 1 || v > 0x0b)
                continue;
            info.rows << Row{i == 0 ? tr("Wear, SLC area") : tr("Wear, main area"),
                             v == 0x0b ? tr("rated life exceeded") : tr("%1–%2 % used").arg((v - 1) * 10).arg(v * 10),
                             emmcStatus(used.at(i), {})};
        }
        const int spare = number(eol);
        if (spare >= 1 && spare <= 3)
            info.rows << Row{tr("Spare blocks"), spare == 1 ? tr("normal") : spare == 2 ? tr("80 % used up") : tr("90 % used up"), emmcStatus({}, eol)};
        info.notes = tr("Maker, wear and date are read from the chip itself.");
    } else {
        const QString version = sdVersion(readFile(dev + "scr"));
        const QStringList classes = sdClasses(readFile(dev + "ssr"));
        info.standard = (version.isEmpty() ? QString("SD") : "SD " + version) + " · " + cardFamily(bytes);
        info.product = QString("%1 · %2").arg(info.model, tr("%1 memory card").arg(cardFamily(bytes)));
        info.features << classes;
        if (!classes.isEmpty()) info.rows << Row{tr("Speed classes"), classes.join(", "), "good"};
        // The number in a speed class is its guaranteed sequential write speed.
        int least = 0;
        static const QRegularExpression digits("^(?:Class |V)(\\d+)$");
        for (const auto &c : classes) {
            const auto m = digits.match(c);
            least = qMax(least, m.hasMatch() ? m.captured(1).toInt() : c == "UHS U3" ? 30 : c == "UHS U1" ? 10 : 0);
        }
        if (least > 0) info.rows << Row{tr("Guaranteed write speed"), QString("%1 MB/s").arg(least), "good"};
        info.notes = tr("Maker, model, date and speed classes are read from the card itself. The maker is the one that made the card, which need not be the brand on the label.");
    }
    for (const auto &[file, label] : {std::pair{"hwrev", "Hardware revision"}, std::pair{"oemid", "OEM ID"}})
        if (const QString v = readFile(dev + file); !v.isEmpty())
            info.rows << Row{tr(label), v, "good"};
    if (const quint64 erase = readFile(dev + "preferred_erase_size").toULongLong(); erase > 0)
        info.rows << Row{tr("Erase unit"), sizeText(erase), "good"};
    if (const QString cid = readFile(dev + "cid"); !cid.isEmpty())
        info.rows << Row{tr("Card ID register (CID)"), cid, "good"};
    return info;
}

static Info usb(const QString &sysBlock, const QString &start, quint64 bytes, const QString &usbIds) {
    QString dir = start;
    for (int i = 0; i < 12 && dir.size() > 4 && !QFile::exists(dir + "/idVendor"); ++i)
        dir = QFileInfo(dir).path();
    if (!QFile::exists(dir + "/idVendor"))
        return {};
    Info info;
    const QString vid = readFile(dir + "/idVendor"), pid = readFile(dir + "/idProduct");
    const auto known = Hardware::pciNames(vid, pid, usbIds.isEmpty() ? QStringLiteral("/usr/share/hwdata/usb.ids") : usbIds);
    const QString maker = readFile(dir + "/manufacturer"), name = readFile(dir + "/product");
    const QString scsi = (readFile(sysBlock + "/device/vendor") + ' ' + readFile(sysBlock + "/device/model")).simplified();
    static const QRegularExpression reader("card.?reader|\\breader\\b|\\b(micro)?sd(hc|xc)?\\b|\\bmmc\\b|multi.?card|\\bSD/MMC\\b|\\bCRW\\b",
                                           QRegularExpression::CaseInsensitiveOption);
    info.type = (known.second + ' ' + name + ' ' + scsi).contains(reader) ? Type::UsbReader : Type::UsbStick;
    const bool isReader = info.type == Type::UsbReader;
    // "SanDisk Corp." + "Ultra" -> "SanDisk Ultra".
    QString brand = known.first.section(',', 0, 0);
    brand.remove(QRegularExpression("\\s+(Corp\\.?|Corporation|Inc\\.?|Ltd\\.?|Co\\.?|Company|Technology|Electronics|International).*$"));
    QString line = known.second;
    if (!line.isEmpty() && !brand.isEmpty() && !line.startsWith(brand, Qt::CaseInsensitive))
        line = brand + ' ' + line;
    if (line.isEmpty()) {
        static const QRegularExpression filler("^(generic|usb|mass|general)$", QRegularExpression::CaseInsensitiveOption);
        line = ((filler.match(maker).hasMatch() ? brand : maker) + ' ' + name).simplified();
    }
    const QString kind = isReader ? tr("%1 card in a USB reader").arg(cardFamily(bytes)) : tr("USB flash drive");
    info.model = isReader ? kind : line;
    info.product = line.isEmpty() ? kind : isReader ? tr("%1, with an %2 card in it").arg(line, cardFamily(bytes)) : line + " · " + kind;
    info.interface = isReader ? "USB (SD)" : "USB";

    const int mbps = readFile(dir + "/speed").toInt();
    const double version = readFile(dir + "/version").toDouble();
    info.standard = version > 0 ? "USB " + QString::number(version, 'f', 1) : QString();
    info.transfer = UsbBridge::speedText(readFile(dir + "/speed"));
    // What gets through in practice, after USB's own overhead.
    const int usable = mbps >= 10000 ? 1000 : mbps >= 5000 ? 450 : mbps >= 480 ? 40 : mbps / 10;
    info.link = tr("%1 · about %2 MB/s at most").arg(info.transfer).arg(usable);
    // A USB 3 device says 2.10 when it had to fall back to USB 2.
    if (mbps == 480)
        info.link += version > 2.05 ? tr(" · may be faster in a USB 3 port") : isReader ? tr(" · the reader itself is USB 2") : tr(" · the drive itself is USB 2");

    info.rows << Row{tr("Type"), kind, "good"};
    info.rows << Row{isReader ? tr("Card reader") : tr("USB database name"), known.second.isEmpty() ? tr("not listed") : QString("%1 %2").arg(known.first, known.second), "good"};
    info.rows << Row{tr("Name the device reports"), (maker + ' ' + name).simplified(), "good"};
    info.rows << Row{tr("USB ID"), vid + ':' + pid, "good"};
    info.rows << Row{tr("Connection"), info.transfer, "good"};
    if (const QString power = readFile(dir + "/bMaxPower"); !power.isEmpty() && power != "0mA")
        info.rows << Row{tr("Power it may draw"), QString(power).replace("mA", " mA"), "good"};
    info.notes = isReader ? tr("A USB reader passes on only the card's capacity. The card's maker, model, production date and speed class can be read in a built-in card slot.")
                          : tr("USB flash drives do not report their controller, flash type or wear.");
    if (isReader)
        info.rows << Row{tr("Card's maker, date and speed class"), tr("hidden by the USB reader"), "unknown"};
    return info;
}

Info describe(const QString &sysBlock, bool removable, quint64 bytes, const QString &usbIds) {
    const QString device = QFileInfo(sysBlock + "/device").canonicalFilePath();
    Info info;
    const QString mmc = readFile(sysBlock + "/device/type");
    if (QFileInfo(sysBlock).fileName().startsWith("mmcblk") && (mmc == "SD" || mmc == "MMC" || mmc == "SDcombo"))
        info = card(sysBlock + "/device/", mmc == "MMC", bytes);
    else if (removable && device.contains("/usb"))
        info = usb(sysBlock, device, bytes, usbIds);
    if (info.type == Type::None)
        return info;
    if (info.type != Type::Emmc)
        info.rows << Row{tr("Wear (S.M.A.R.T.)"), tr("not reported by this kind of drive"), "unknown"};
    const bool locked = readFile(sysBlock + "/ro") == "1";
    if (locked && info.health != "bad")
        info.health = "caution";
    info.rows << Row{tr("Write protection"), locked ? tr("on: lock switch, or the flash is worn out") : tr("off"), locked ? "caution" : "good"};
    if (removable && info.type != Type::Emmc)
        info.features << tr("Removable");
    if (locked)
        info.features << tr("Read-only");
    const QString trim = readFile(sysBlock + "/queue/discard_max_bytes");
    if (!trim.isEmpty() && trim != "0")
        info.features << "TRIM";
    if (const QString sector = readFile(sysBlock + "/queue/logical_block_size"); !sector.isEmpty())
        info.rows << Row{tr("Sector size"), sector + " B", "good"};
    return info;
}

QList<Row> activity(const QString &sysBlock) {
    const auto n = readFile(sysBlock + "/stat").split(' ', Qt::SkipEmptyParts);
    if (n.size() < 7)
        return {};
    const auto text = [](quint64 sectors) {
        const double mb = sectors * 512 / 1e6;
        return mb >= 1000 ? QString("%1 GB").arg(QLocale().toString(mb / 1000, 'f', 1)) : QString("%1 MB").arg(QLocale().toString(mb, 'f', 0));
    };
    return {Row{tr("Read since plugged in"), text(n.at(2).toULongLong()), "good"},
            Row{tr("Written since plugged in"), text(n.at(6).toULongLong()), "good"}};
}

} // namespace Flash
