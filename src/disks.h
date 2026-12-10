#pragma once

#include <QObject>
#include <QTimer>
#include <QVariantList>

// Reads every drive's identity and S.M.A.R.T. data from udisks over the
// system bus. udisks lets the logged-in user read cached S.M.A.R.T. data
// without root, which is what makes the app work on any desktop distro
// (Arch, Fedora, Bazzite) without a helper or a password prompt.
class DiskMonitor : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList disks READ disks NOTIFY changed)
    Q_PROPERTY(int current READ current WRITE setCurrent NOTIFY currentChanged)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString updated READ updated NOTIFY changed)

public:
    explicit DiskMonitor(QObject *parent = nullptr);

    QVariantList disks() const { return m_disks; }
    QString error() const { return m_error; }
    QString updated() const { return m_updated; }
    int current() const { return m_current; }
    void setCurrent(int index);

    // Rereads everything udisks has cached. With smartUpdate the drives are
    // asked for fresh numbers first, except ones that are spun down.
    Q_INVOKABLE void refresh(bool smartUpdate = false);
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();

signals:
    void changed();
    void currentChanged();

private:
    void read();

    QVariantList m_disks;
    QString m_error;
    QString m_updated;
    int m_current = 0;
    QTimer m_timer;
    int m_pending = 0;
};
