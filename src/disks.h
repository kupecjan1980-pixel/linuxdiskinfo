#pragma once

#include <QHash>
#include <QSet>
#include <QObject>
#include <QProcess>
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
    // Why reading drives behind a USB bridge failed, if it did.
    Q_PROPERTY(QString bridgeError READ bridgeError NOTIFY changed)
    Q_PROPERTY(bool bridgeBusy READ bridgeBusy NOTIFY changed)

public:
    explicit DiskMonitor(QObject *parent = nullptr);

    QVariantList disks() const { return m_disks; }
    QString error() const { return m_error; }
    QString updated() const { return m_updated; }
    int current() const { return m_current; }
    QString bridgeError() const { return m_bridgeError; }
    bool bridgeBusy() const { return m_bridgeBusy; }
    void setCurrent(int index);

    // Rereads everything udisks has cached. With smartUpdate the drives are
    // asked for fresh numbers first, except ones that are spun down.
    Q_INVOKABLE void refresh(bool smartUpdate = false);
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    ~DiskMonitor() override;
    // Reads NVMe drives in USB enclosures through their bridge chip. That
    // needs root, so a helper is started through pkexec. The first time ever
    // asks for the password and sets it up (UsbBridge::setup); from then on
    // it is started without asking, as soon as such a drive is there. It
    // stays for the session and every refresh reads those drives again.
    Q_INVOKABLE void readBridges();

signals:
    void changed();
    void currentChanged();

private slots:
    // A drive, card or mount came or went.
    void hotplug() { m_hotplug.start(); }

private:
    void read();
    void askHelper(bool wake);
    void helperOutput();

    // Bridged drives: device -> parsed Identify + S.M.A.R.T. data.
    QHash<QString, QVariantMap> m_bridgeData;
    QStringList m_bridgeDevices;
    // Reads and writes the drive had done when it was last asked, and the
    // drives that failed to answer: what the minute timer goes by.
    QHash<QString, quint64> m_bridgeIos;
    QSet<QString> m_bridgeFailed;
    QProcess *m_helper = nullptr;
    QString m_bridgeError;
    bool m_bridgeBusy = false;
    bool m_helperFailed = false;   // the set-up helper didn't start: ask again
    int m_helperPending = 0;

    QVariantList m_disks;
    QString m_error;
    QString m_updated;
    int m_current = 0;
    QTimer m_timer;
    QTimer m_hotplug;
    int m_pending = 0;
};
