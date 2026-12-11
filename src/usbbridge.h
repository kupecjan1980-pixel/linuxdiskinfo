#pragma once

#include <QByteArray>
#include <QString>
#include <QVariantMap>

// NVMe drives in USB enclosures. udisks only knows ATA pass-through, so a
// drive behind a USB-to-NVMe bridge shows nothing but its size. The common
// bridge chips each have a vendor SCSI command that tunnels NVMe admin
// commands; these read the drive's Identify data and S.M.A.R.T. log through
// it, the way CrystalDiskInfo and smartctl (-d sntjmicron, sntasmedia,
// sntrealtek) do. Sending SCSI commands needs root, so the window runs this
// in a small helper started through pkexec.
namespace UsbBridge {

enum class Chip { None, JMicron, ASMedia, Realtek };

struct Info {
    Chip chip = Chip::None;
    QString name;    // "JMicron JMS583"
    QString usb;     // "USB 3.2 Gen 2 (10 Gb/s) · UASP"
    int maxMbps = 0; // what the bridge chip can do, when known
    int mbps = 0;    // what the link runs at now
};

// Looks up the USB device a /sys/block/sdX disk hangs off.
Info detect(const QString &sysBlock);

// The two pages read from the drive, or why they could not be read.
struct Raw {
    QByteArray identify;   // Identify Controller, 4096 bytes
    QByteArray smart;      // SMART / Health Information log, 512 bytes
    QString error;
};

// Needs read access to the device node, which in practice means root.
Raw read(const QString &device, Chip chip);

// Turns the pages into the names udisks uses for NVMe drives
// (percent_used, total_data_read in bytes, …), plus model, serial,
// firmware, nvmeRevision, warnings, temperature (K), powerOnHours, trim
// and writeCache. Empty when the pages are not plausible.
QVariantMap parse(const QByteArray &identify, const QByteArray &smart);

// `linuxdiskinfo bridge-helper`, run as root: reads device paths from
// stdin, one per line, and answers each with one line of JSON holding the
// two pages in base64. It only ever sends the fixed read commands above,
// and only to whole USB disks behind a known bridge.
int helper();

}
