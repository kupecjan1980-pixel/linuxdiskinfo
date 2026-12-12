#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// SD cards, eMMC and USB flash drives. They have no S.M.A.R.T., but a good
// deal can be read about them without root: a card in a built-in slot hands
// the kernel its registers (maker, model, production date, speed classes;
// eMMC also its wear), and a USB stick or card reader has its USB identity.
// A USB card reader hides the card's registers: only the capacity gets through.
namespace Flash {

enum class Type { None, Sd, Emmc, UsbStick, UsbReader };

struct Row {
    QString name, value, status; // status as in Health: good, caution, bad, unknown
};

struct Info {
    Type type = Type::None;
    QString model;      // "SanDisk Ultra", "Samsung EVO…", empty when nothing is known
    QString product;    // what it is, for the Product row
    QString notes;      // explanation shown on hover
    QString interface;  // "USB", "SD", "eMMC"
    QString standard;   // "SD 6.x (SDXC)", "USB 3.2"
    QString transfer;
    QString link;
    QString health = "unknown";
    QStringList features;
    QList<Row> rows;
};

// sysBlock is /sys/block/<name>; removable comes from udisks. usbIds is the
// usb.ids file, empty for the system's.
Info describe(const QString &sysBlock, bool removable, quint64 bytes, const QString &usbIds = {});

// Reads and writes since the drive was plugged in, from the kernel.
QList<Row> activity(const QString &sysBlock);

// What a card's SD Status and SCR registers (hex, as in sysfs) say.
QStringList sdClasses(const QString &ssr);
QString sdVersion(const QString &scr);
// eMMC: wear estimates ("0x01 0x02") and spare blocks ("0x01") -> status.
QString emmcStatus(const QString &lifeTime, const QString &preEol);

} // namespace Flash
