#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// The rules that turn raw S.M.A.R.T. numbers into CrystalDiskInfo's four
// states (good, caution, bad, unknown). They are plain functions so the tests
// can feed them made-up drives.
namespace Health {

// One ATA attribute as udisks reports it. udisks (libatasmart) does not hand
// out the raw 48-bit field; it gives a "pretty" value in a known unit instead.
struct AtaAttribute {
    int id = 0;
    QString name;
    int flags = 0;
    int value = 0;
    int worst = 0;
    int threshold = 0;
    qint64 pretty = 0;
    int unit = 0; // 0 unknown, 1 none, 2 ms, 3 sectors, 4 mK, 5 small %, 6 %, 7 MB
};

enum class Kind { Hdd, Ssd, Nvme };

// Remaining life of an ATA SSD in percent from the attributes vendors use
// for it, or -1 when the drive reports none.
int ataLife(const QList<AtaAttribute> &attributes);

QString ataStatus(const QList<AtaAttribute> &attributes, bool failing, bool ssd);
QString nvmeStatus(const QStringList &criticalWarnings, int availableSpare, int spareThreshold,
                   quint64 mediaErrors, int life);

// Status of one attribute row, for the colored dot in the table.
QString attributeStatus(const AtaAttribute &attribute);

// Temperature status. warning and critical come from the drive when it
// reports them (NVMe), otherwise pass 0 for the defaults of the kind.
QString temperatureStatus(int celsius, Kind kind, int warning = 0, int critical = 0);

// The attribute's raw count in its natural unit (hours, degrees, sectors).
qint64 rawValue(const AtaAttribute &attribute);
QString rawText(const AtaAttribute &attribute);

// "reallocated-sector-count" -> "Reallocated Sector Count".
QString attributeName(int id, const QString &udisksName);

// Decimal units, as drive makers and CrystalDiskInfo count them.
QString capacityText(quint64 bytes);
QString totalText(double bytes);

} // namespace Health
