#pragma once

#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QVariantList>
#include <QVariantMap>

class QNetworkReply;
class QProcess;

// The app's looks. Two built-in skins are drawn by QML; every other skin is a
// CrystalDiskInfo theme folder (theme.ini plus PNGs), read as it is, so the
// Shizuku, Kurei Kei and Aoi editions' themes work unchanged and switch live.
//
// The anime artwork belongs to its artists and is not part of this program.
// download() fetches an edition from CrystalDiskInfo's official SourceForge
// page onto the user's own machine, and importPath() takes a zip or folder
// the user already has.
class SkinManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList skins READ skins NOTIFY skinsChanged)
    Q_PROPERTY(QString current READ current WRITE setCurrent NOTIFY currentChanged)
    Q_PROPERTY(QVariantMap colors READ colors NOTIFY currentChanged)
    Q_PROPERTY(bool builtin READ builtin NOTIFY currentChanged)
    Q_PROPERTY(QString title READ title NOTIFY currentChanged)
    Q_PROPERTY(QString background READ background NOTIFY currentChanged)
    Q_PROPERTY(QString copyright READ copyright NOTIFY currentChanged)
    Q_PROPERTY(int characterPosition READ characterPosition NOTIFY currentChanged)
    Q_PROPERTY(QString themesDirectory READ themesDirectory CONSTANT)
    Q_PROPERTY(bool busy READ busy NOTIFY jobChanged)
    Q_PROPERTY(double progress READ progress NOTIFY jobChanged)
    Q_PROPERTY(QString jobText READ jobText NOTIFY jobChanged)
    Q_PROPERTY(QVariantList editions READ editions CONSTANT)

public:
    struct Skin {
        QString id, directory, edition, title, author;
        QStringList parents;
        QVariantMap colors;
        int position = 0; // 0: character on the left, 1: on the right, -1: no character
        bool builtin = false;
    };

    // themesDirectory and settingsFile default to the user's data and config
    // folders; tests pass temporary ones.
    explicit SkinManager(const QString &themesDirectory = {}, const QString &settingsFile = {},
                         QObject *parent = nullptr);

    QVariantList skins() const;
    QString current() const { return m_current; }
    void setCurrent(const QString &id);
    QVariantMap colors() const { return skin().colors; }
    bool builtin() const { return skin().builtin; }
    QString title() const;
    QString background() const;
    QString copyright() const;
    int characterPosition() const;
    QString themesDirectory() const { return m_directory; }
    bool busy() const { return !m_job.isEmpty(); }
    double progress() const { return m_progress; }
    QString jobText() const { return m_jobText; }
    QVariantList editions() const;

    // file:// URL of the best-resolution PNG named base (diskStatusGood,
    // temperatureCaution, …) for the current skin, searching its parent
    // themes; empty when the skin has none. QML passes the current id as a
    // second argument so its bindings re-evaluate on a switch.
    Q_INVOKABLE QString image(const QString &base, const QString & = {}) const;
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void rescan();
    Q_INVOKABLE void download(const QString &edition);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE bool importPath(const QString &path);

    // Parsing helpers, public for the tests.
    static Skin readTheme(const QString &directory);
    static QString bestImage(const QString &directory, const QString &base);
    static QString prettyTitle(const QString &id, const QString &edition);
    // Copies every theme found in an extracted folder into the themes folder
    // and returns how many it copied.
    static int installThemes(const QString &source, const QString &themesDirectory);

signals:
    void skinsChanged();
    void currentChanged();
    void jobChanged();
    void message(const QString &text);

private:
    const Skin &skin() const;
    const Skin *find(const QString &id) const;
    QStringList chain(const Skin &s) const;
    QString findImage(const Skin &s, const QStringList &bases) const;
    QString findPattern(const Skin &s, const QString &suffix) const;
    void finishJob(const QString &text);
    void extract(const QString &zip, const QString &label);
    void makeThumbnails();

    QString m_directory;
    QString m_settingsFile;
    bool m_systemThemes = true;
    QList<Skin> m_skins;
    QString m_current;
    mutable QHash<QString, QString> m_imageCache;
    QHash<QString, QString> m_thumbs;

    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_reply;
    QPointer<QProcess> m_process;
    QString m_job;
    QString m_jobText;
    double m_progress = 0;
};
