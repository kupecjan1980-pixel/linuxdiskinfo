#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVersionNumber>

class QNetworkReply;

// Keeps the app and its drive database current from GitHub.
//
// The app: the newest release is compared with the running version; the
// release notes of every newer version are collected for the user; and,
// when the binary sits in a folder the user can write (~/.local/bin), the
// build made for this Qt is downloaded, test-run and swapped in, ready on
// the next start. A packaged install (/usr/bin) only reports the update.
//
// The database: drives.json from the main branch, kept in the data folder
// when it is newer than the built-in one, so new drive models need no new
// release.
class Updater : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString current READ current CONSTANT)
    Q_PROPERTY(QString latest READ latest NOTIFY changed)
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString notes READ notes NOTIFY changed)
    Q_PROPERTY(QString currentNotes READ currentNotes CONSTANT)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(double progress READ progress NOTIFY changed)
    Q_PROPERTY(bool canInstall READ canInstall NOTIFY changed)
    Q_PROPERTY(bool automatic READ automatic WRITE setAutomatic NOTIFY changed)
    Q_PROPERTY(int databaseVersion READ databaseVersion NOTIFY databaseChanged)

public:
    explicit Updater(const QString &version, QObject *parent = nullptr);

    QString current() const { return m_current.toString(); }
    QString latest() const { return m_latest.isNull() ? QString() : m_latest.toString(); }
    // idle, checking, available, downloading, installed, uptodate, error
    QString state() const { return m_state; }
    QString notes() const { return m_notes; }
    QString currentNotes() const;
    QString message() const { return m_message; }
    double progress() const { return m_progress; }
    bool canInstall() const;
    bool automatic() const;
    void setAutomatic(bool on);
    int databaseVersion() const;

    // The command line decides itself when to install.
    void setAutoInstall(bool on) { m_autoInstall = on; }

    Q_INVOKABLE void check();
    Q_INVOKABLE void install();
    // Starts the installed version with these arguments and quits.
    Q_INVOKABLE void restart(const QStringList &arguments = {});
    // The previous version when this start is the first after an update.
    Q_INVOKABLE QString takeUpdatedFrom();

    // Helpers, public for the tests.
    static QString notesFor(const QString &changelog, const QString &version);
    static QString pickAsset(const QStringList &names, const QString &qtVersion);
    static int jsonVersion(const QByteArray &json);
    static QString cachedDatabasePath();

signals:
    void changed();
    void databaseChanged();

private:
    void setState(const QString &state, const QString &message = {});
    void checkDatabase();

    QVersionNumber m_current, m_latest;
    QString m_state = "idle";
    QString m_notes, m_message, m_assetUrl;
    double m_progress = 0;
    bool m_autoInstall = true;
    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_reply;
    QTimer m_timer;
};
