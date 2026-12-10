#include "health.h"

#include <QHash>
#include <QLocale>

namespace Health {

static const AtaAttribute *find(const QList<AtaAttribute> &attributes, int id) {
    for (const auto &a : attributes)
        if (a.id == id)
            return &a;
    return nullptr;
}

int ataLife(const QList<AtaAttribute> &attributes) {
    // The normalized value of these counts down from 100 as the flash wears.
    // Order matters: 231 and 233 are the most common dedicated life counters.
    for (int id : {231, 233, 232, 202, 169, 177, 173}) {
        const AtaAttribute *a = find(attributes, id);
        if (a && a->value > 0 && a->value <= 100)
            return a->value;
    }
    return -1;
}

QString attributeStatus(const AtaAttribute &a) {
    if (a.threshold > 0 && a.value > 0 && a.value <= a.threshold)
        return "bad";
    if ((a.id == 5 || a.id == 197 || a.id == 198) && rawValue(a) > 0)
        return "caution";
    return "good";
}

QString ataStatus(const QList<AtaAttribute> &attributes, bool failing, bool ssd) {
    if (attributes.isEmpty() && !failing)
        return "unknown";
    if (failing)
        return "bad";
    bool caution = false;
    for (const auto &a : attributes) {
        const QString s = attributeStatus(a);
        if (s == "bad")
            return "bad";
        caution = caution || s == "caution";
    }
    const int life = ssd ? ataLife(attributes) : -1;
    if (life >= 0 && life <= 10)
        caution = true;
    return caution ? "caution" : "good";
}

QString nvmeStatus(const QStringList &warnings, int spare, int spareThreshold, quint64 mediaErrors, int life) {
    // A temperature warning passes when the drive cools down; the others mean
    // the drive is losing its spare area or has gone read-only.
    for (const auto &w : warnings)
        if (w != "temperature")
            return "bad";
    if (spareThreshold > 0 && spare < spareThreshold)
        return "bad";
    if (warnings.contains("temperature") || mediaErrors > 0 || (life >= 0 && life <= 10))
        return "caution";
    return "good";
}

QString temperatureStatus(int celsius, Kind kind, int warning, int critical) {
    if (celsius <= 0)
        return "unknown";
    int caution = 50, bad = 55; // spinning disks wear out fast when hot
    if (kind == Kind::Ssd) {
        caution = 60;
        bad = 70;
    } else if (kind == Kind::Nvme) {
        caution = warning > 0 ? warning : 70;
        bad = critical > 0 ? critical : 80;
    }
    return celsius >= bad ? "bad" : celsius >= caution ? "caution" : "good";
}

qint64 rawValue(const AtaAttribute &a) {
    switch (a.unit) {
    case 2: return a.id == 9 || a.id == 240 ? a.pretty / 3600000 : a.pretty; // ms -> hours for power-on
    case 4: return (a.pretty - 273150) / 1000;                              // millikelvin -> °C
    default: return a.pretty;
    }
}

QString rawText(const AtaAttribute &a) {
    const QLocale l;
    const qint64 v = rawValue(a);
    switch (a.unit) {
    case 2: return a.id == 9 || a.id == 240 ? QString("%1 h").arg(l.toString(v)) : QString("%1 ms").arg(l.toString(v));
    case 3: return l.toString(v);
    case 4: return QString("%1 °C").arg(v);
    case 5:
    case 6: return QString("%1 %").arg(v);
    case 7: return totalText(double(v) * 1e6);
    default: return l.toString(v);
    }
}

QString attributeName(int id, const QString &name) {
    if (name.isEmpty() || name.startsWith("attribute-"))
        return id ? QStringLiteral("Vendor Specific") : QStringLiteral("Unknown");
    static const QHash<QString, QString> known{
        {"temperature-celsius-2", "Temperature"},
        {"temperature-celsius", "Temperature"},
        {"airflow-temperature-celsius", "Airflow Temperature"},
        {"udma-crc-error-count", "UltraDMA CRC Error Count"},
        {"hardware-ecc-recovered", "Hardware ECC Recovered"},
        {"total-lbas-written", "Total Host Writes"},
        {"total-lbas-read", "Total Host Reads"},
        {"current-pending-sector", "Current Pending Sector Count"},
        {"offline-uncorrectable", "Uncorrectable Sector Count"},
    };
    if (known.contains(name))
        return known.value(name);
    QStringList words = name.split('-', Qt::SkipEmptyParts);
    for (auto &w : words)
        w[0] = w[0].toUpper();
    return words.join(' ');
}

QString capacityText(quint64 bytes) {
    const double gb = bytes / 1e9;
    return gb >= 1000 * 10 ? QString("%1 TB").arg(QLocale().toString(gb / 1000, 'f', 1))
                           : QString("%1 GB").arg(QLocale().toString(gb, 'f', 1));
}

QString totalText(double bytes) {
    const double gb = bytes / 1e9;
    return gb >= 100000 ? QString("%1 TB").arg(QLocale().toString(gb / 1000, 'f', 0))
                        : QString("%1 GB").arg(QLocale().toString(gb, 'f', 0));
}

} // namespace Health
