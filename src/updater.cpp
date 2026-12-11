#include "updater.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

#include <cstdio>

static const char *Repo = "kupecjan1980-pixel/linuxdiskinfo";

static QString settingsFile() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/linuxdiskinfo/settings.ini";
}

static QNetworkRequest request(const QString &url) {
    QNetworkRequest r{QUrl(url)};
    r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    r.setHeader(QNetworkRequest::UserAgentHeader, "linuxdiskinfo");
    r.setRawHeader("Accept", "application/vnd.github+json");
    return r;
}

Updater::Updater(const QString &version, QObject *parent)
    : QObject(parent), m_current(QVersionNumber::fromString(version)) {
    // Every six hours while the app is open, plus shortly after it starts.
    m_timer.setInterval(6 * 60 * 60 * 1000);
    connect(&m_timer, &QTimer::timeout, this, &Updater::check);
    m_timer.start();
}

QString Updater::cachedDatabasePath() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/linuxdiskinfo/drives.json";
}

int Updater::jsonVersion(const QByteArray &json) {
    return QJsonDocument::fromJson(json).object().value("version").toInt();
}

int Updater::databaseVersion() const {
    QFile builtin(":/drives.json"), cached(cachedDatabasePath());
    int v = builtin.open(QIODevice::ReadOnly) ? jsonVersion(builtin.readAll()) : 0;
    if (cached.open(QIODevice::ReadOnly))
        v = qMax(v, jsonVersion(cached.readAll()));
    return v;
}

bool Updater::automatic() const {
    return QSettings(settingsFile(), QSettings::IniFormat).value("autoUpdate", true).toBool();
}

void Updater::setAutomatic(bool on) {
    QSettings(settingsFile(), QSettings::IniFormat).setValue("autoUpdate", on);
    emit changed();
}

// The running binary can be replaced when the user owns its folder, as with
// ~/.local/bin; a package in /usr/bin is updated by the package manager.
bool Updater::canInstall() const {
    return !m_assetUrl.isEmpty() && QFileInfo(QCoreApplication::applicationDirPath()).isWritable();
}

QString Updater::notesFor(const QString &changelog, const QString &version) {
    // CHANGELOG.md: "## 0.2.0 — 2026-12-10" headings, newest first.
    const QStringList lines = changelog.split('\n');
    QStringList out;
    bool inside = false;
    for (const auto &line : lines) {
        if (line.startsWith("## ")) {
            if (inside)
                break;
            inside = line.mid(3).section(' ', 0, 0) == version;
            continue;
        }
        if (inside)
            out << line;
    }
    return out.join('\n').trimmed();
}

QString Updater::currentNotes() const {
    QFile f(":/CHANGELOG.md");
    return f.open(QIODevice::ReadOnly) ? notesFor(QString::fromUtf8(f.readAll()), current()) : QString();
}

// Release binaries are named linuxdiskinfo-x86_64-qt6.11; a build runs on
// its own Qt minor version and every later one, so take the newest build
// that is not newer than the Qt this app runs on.
QString Updater::pickAsset(const QStringList &names, const QString &qtVersion) {
    const QVersionNumber qt = QVersionNumber::fromString(qtVersion);
    const QString arch = QSysInfo::currentCpuArchitecture() == "arm64" ? "aarch64" : "x86_64";
    QString best;
    QVersionNumber bestQt;
    for (const auto &name : names) {
        const auto m = QRegularExpression("^linuxdiskinfo-" + arch + "-qt(\\d+\\.\\d+)$").match(name);
        if (!m.hasMatch())
            continue;
        const QVersionNumber v = QVersionNumber::fromString(m.captured(1));
        if (v <= QVersionNumber(qt.majorVersion(), qt.minorVersion()) && (best.isEmpty() || v > bestQt)) {
            best = name;
            bestQt = v;
        }
    }
    return best;
}

void Updater::setState(const QString &state, const QString &message) {
    m_state = state;
    m_message = message;
    emit changed();
}

void Updater::check() {
    if (m_state == "checking" || m_state == "downloading")
        return;
    checkDatabase();
    if (m_state == "installed")
        return; // already swapped in; waiting for a restart
    setState("checking");
    m_reply = m_network.get(request(QString("https://api.github.com/repos/%1/releases?per_page=30").arg(Repo)));
    connect(m_reply, &QNetworkReply::finished, this, [this, reply = m_reply.data()] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            return setState("error", status ? tr("GitHub answered with HTTP %1.").arg(status)
                                            : tr("GitHub cannot be reached (%1).").arg(reply->errorString()));
        }
        const auto releases = QJsonDocument::fromJson(reply->readAll()).array();
        QStringList notes;
        QVersionNumber newest;
        QString assetUrl;
        for (const auto &v : releases) {
            const auto r = v.toObject();
            if (r.value("draft").toBool() || r.value("prerelease").toBool())
                continue;
            const auto version = QVersionNumber::fromString(r.value("tag_name").toString().remove('v'));
            if (version <= m_current)
                continue;
            QStringList names;
            QHash<QString, QString> urls;
            for (const auto &a : r.value("assets").toArray()) {
                names << a.toObject().value("name").toString();
                urls.insert(names.last(), a.toObject().value("browser_download_url").toString());
            }
            // A release whose build for this system's Qt isn't there (yet) is
            // not offered: there would be nothing to install.
            const QString asset = pickAsset(names, qVersion());
            if (asset.isEmpty() && QFileInfo(QCoreApplication::applicationDirPath()).isWritable())
                continue;
            notes << "### " + version.toString() + "\n\n" + r.value("body").toString().trimmed();
            if (version > newest) {
                newest = version;
                assetUrl = urls.value(asset);
            }
        }
        if (newest.isNull()) {
            m_latest = m_current;
            return setState("uptodate");
        }
        m_latest = newest;
        m_notes = notes.join("\n\n");
        m_assetUrl = assetUrl;
        setState("available");
        if (m_autoInstall && automatic() && canInstall())
            install();
    });
}

void Updater::install() {
    if (!canInstall() || m_state == "downloading")
        return;
    const QString target = QCoreApplication::applicationFilePath();
    const QString fresh = target + ".new";
    auto *out = new QSaveFile(fresh, this);
    if (!out->open(QIODevice::WriteOnly)) {
        delete out;
        return setState("error", tr("Cannot write %1.").arg(fresh));
    }
    m_progress = 0;
    setState("downloading");
    m_reply = m_network.get(request(m_assetUrl));
    connect(m_reply, &QNetworkReply::readyRead, this, [this, out] { out->write(m_reply->readAll()); });
    connect(m_reply, &QNetworkReply::downloadProgress, this, [this](qint64 got, qint64 total) {
        m_progress = total > 0 ? double(got) / total : 0;
        emit changed();
    });
    connect(m_reply, &QNetworkReply::finished, this, [this, out, fresh, target, reply = m_reply.data()] {
        reply->deleteLater();
        out->write(reply->readAll());
        const bool ok = reply->error() == QNetworkReply::NoError && out->commit();
        delete out;
        if (!ok) {
            QFile::remove(fresh);
            return setState("error", reply->errorString());
        }
        QFile::setPermissions(fresh, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner |
                                     QFile::ReadGroup | QFile::ExeGroup | QFile::ReadOther | QFile::ExeOther);
        // Run the new build once before trusting it: a binary that cannot
        // start on this system never replaces a working one.
        QProcess probe;
        probe.start(fresh, {"--version"});
        const bool runs = probe.waitForFinished(15000) && probe.exitCode() == 0 &&
                          probe.readAllStandardOutput().contains(m_latest.toString().toUtf8());
        if (!runs) {
            QFile::remove(fresh);
            return setState("error", tr("The new version does not start on this system; keeping %1.").arg(current()));
        }
        // Renaming over the running file is safe on Linux: the old one stays
        // in memory until this process ends.
        if (::rename(QFile::encodeName(fresh).constData(), QFile::encodeName(target).constData()) != 0) {
            QFile::remove(fresh);
            return setState("error", tr("Cannot replace %1.").arg(target));
        }
        setState("installed");
    });
}

void Updater::restart(const QStringList &arguments) {
    QProcess::startDetached(QCoreApplication::applicationFilePath(), arguments);
    QCoreApplication::quit();
}

// The version the user last ran; a newer one shows its notes once.
QString Updater::takeUpdatedFrom() {
    QSettings settings(settingsFile(), QSettings::IniFormat);
    const QString seen = settings.value("seenVersion").toString();
    settings.setValue("seenVersion", current());
    return !seen.isEmpty() && QVersionNumber::fromString(seen) < m_current ? seen : QString();
}

void Updater::checkDatabase() {
    auto *reply = m_network.get(request(QString("https://raw.githubusercontent.com/%1/main/src/drives.json").arg(Repo)));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const QByteArray json = reply->readAll();
        if (reply->error() != QNetworkReply::NoError || jsonVersion(json) <= databaseVersion())
            return;
        // Only a database that parses and has drives is kept.
        if (QJsonDocument::fromJson(json).object().value("drives").toArray().isEmpty())
            return;
        QDir().mkpath(QFileInfo(cachedDatabasePath()).absolutePath());
        QSaveFile file(cachedDatabasePath());
        if (file.open(QIODevice::WriteOnly) && file.write(json) == json.size() && file.commit())
            emit databaseChanged();
    });
}
