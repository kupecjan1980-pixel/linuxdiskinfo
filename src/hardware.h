#pragma once

#include <QString>
#include <QStringList>
#include <QVariantMap>

// What a drive is built from: product line, controller, DRAM, NAND, cache.
// Drives do not report most of this, so it comes from three places, best
// first:
//  1. NVMe: the controller's PCI ID, named by the system's pci.ids database
//     (it often says which controller and whether the drive is DRAM-less).
//  2. NVMe: whether the drive asked the kernel for a host memory buffer,
//     which only DRAM-less drives do (/sys/class/nvme/nvmeX/hmb exists).
//  3. A small built-in database of models (drives.json), for SATA SSDs, hard
//     disks and NAND types that no interface reveals.
namespace Hardware {

struct Info {
    QString product, controller, dram, nand, cache, notes;
    QString chip; // cores, clock, foundry and flash channels of the controller
    QString dramSize, dramSpeed;
    QStringList reported; // fields that come from databases, not the maker
    bool known = false;   // the model is in the database
    QVariantMap toMap() const;
};

// pciName: the device line from pci.ids, e.g.
// "NV2 NVMe SSD [SM2267XT] (DRAM-less)". vendorName: its vendor line.
Info fromPci(const QString &vendorName, const QString &pciName);

// Looks up "1dbe" / "5216" in pci.ids; empty strings when unknown.
QPair<QString, QString> pciNames(const QString &vendorId, const QString &deviceId,
                                 const QString &idsFile = {});

// What an NVMe drive says about itself in its Identify data, which also
// comes through a USB bridge, where there is no PCI device to look at.
struct Identity {
    int vid = 0, ssvid = 0;
    QString nqn;
    int hmbMb = 0; // host memory asked for; only DRAM-less drives do
};

// The controller and DRAM-lessness from that. Makers that build on a bought
// controller often leave its maker's marks in: Maxio's firmware names the
// chip in the subsystem name ("nqn.2014-08.com.maxio:nvme:1202:…" is a
// MAP1202), InnoGrit's in the subsystem vendor ID.
Info fromIdentity(const Identity &id, const QString &idsFile = {});

// The model database; catalog is the JSON text (tests pass their own).
Info fromDatabase(const QString &model, const QString &firmware, const QByteArray &catalog = {}, quint64 bytes = 0);

// How the DRAM and NAND rows read, with what is not published said so.
QString dramText(const Info &info);
QString nandText(const Info &info, bool ssd);

// "2× Cortex-R5 525 MHz · TSMC 28 nm · 4 channels 1,066 MT/s"
// for a controller the database's chip list knows; empty otherwise.
QString chipText(const QString &controller, const QByteArray &catalog = {});

// Everything known about one drive. sysBlock is /sys/block/<name>.
Info describe(const QString &model, const QString &firmware, const QString &sysBlock, bool nvme, bool ssd,
              quint64 bytes, const Identity &identity = {});

} // namespace Hardware
