#include "skins.h"

#include <QColor>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QImage>
#include <QImageReader>
#include <QNetworkReply>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>
#include <QtConcurrent>

// CrystalDiskInfo's editions on SourceForge. The version is the newest one
// known when this was written; download() looks for a newer one first.
static const char *KnownVersion = "9.9.5";
struct Edition { const char *id, *file, *title, *size; };
static const Edition Editions[] = {
    {"Shizuku", "Shizuku", "Shizuku Edition", "250 MB"},
    {"KureiKei", "KureiKei", "Kurei Kei Edition", "120 MB"},
    {"Aoi", "Aoi", "Aoi Edition", "65 MB"},
};

static const char *ScaleSuffixes[] = {"-300", "-250", "-200", "-150", "-125", "-100", ""};

static QVariantMap builtinColors(bool dark) {
    if (dark)
        return {{"labelText", "#e6e6e6"}, {"buttonText", "#ffffff"}, {"listText1", "#e6e6e6"},
                {"listText2", "#e6e6e6"}, {"listBg1", "#16161a"}, {"listBg2", "#1d1d22"},
                {"listLine1", "#2c2c33"}, {"listLine2", "#24242a"}, {"glass", "#0e0e10"},
                {"glassAlpha", 1.0}, {"dark", true}, {"window", "#0e0e10"}};
    return {{"labelText", "#000000"}, {"buttonText", "#000000"}, {"listText1", "#000000"},
            {"listText2", "#000000"}, {"listBg1", "#ffffff"}, {"listBg2", "#f8f8f8"},
            {"listLine1", "#e0e0e0"}, {"listLine2", "#f0f0f0"}, {"glass", "#f3f3f3"},
            {"glassAlpha", 1.0}, {"dark", false}, {"window", "#f3f3f3"}};
}

SkinManager::SkinManager(const QString &themesDirectory, const QString &settingsFile, QObject *parent)
    : QObject(parent),
      m_directory(!themesDirectory.isEmpty() ? themesDirectory
                  : QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/linuxdiskinfo/themes"),
      m_settingsFile(!settingsFile.isEmpty() ? settingsFile
                     : QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/linuxdiskinfo/settings.ini") {
    m_systemThemes = themesDirectory.isEmpty();
    QDir().mkpath(m_directory);
    rescan();
    const QString saved = QSettings(m_settingsFile, QSettings::IniFormat).value("skin").toString();
    // Anime themes are the point of the app: once some are installed, a first
    // start shows the original Shizuku rather than a plain skin.
    m_current = find(saved) ? saved : find("Shizuku") ? "Shizuku" : "builtin:dark";
}

// -- reading themes -----------------------------------------------------------

QString SkinManager::bestImage(const QString &directory, const QString &base) {
    for (const char *suffix : ScaleSuffixes) {
        const QString path = directory + "/" + base + suffix + ".png";
        if (QFileInfo::exists(path))
            return path;
    }
    return {};
}

QString SkinManager::prettyTitle(const QString &id, const QString &edition) {
    QString name = id.section('~', 0, 0), artist = id.section('~', 1);
    if (!edition.isEmpty() && name.startsWith(edition))
        name = name.mid(edition.size());
    // "MaidCool" -> "Maid Cool", "7thAnniversary" -> "7th Anniversary".
    name.replace(QRegularExpression("([a-z])with([A-Z])"), "\\1 with \\2");
    name.replace(QRegularExpression("([a-z])([A-Z])"), "\\1 \\2");
    name.replace(QRegularExpression("([0-9][a-z]+)([A-Z])"), "\\1 \\2");
    name = name.trimmed();
    if (name.isEmpty())
        name = QStringLiteral("Original");
    if (!artist.isEmpty())
        name += " · " + artist.replace('_', ' ');
    return name;
}

SkinManager::Skin SkinManager::readTheme(const QString &directory) {
    Skin s;
    s.directory = directory;
    s.id = QFileInfo(directory).fileName();
    for (const char *e : {"Shizuku", "KureiKei", "Aoi"})
        if (s.id.startsWith(e))
            s.edition = e;

    // theme.ini is UTF-8 or UTF-16 with a BOM, and its values end in ';'. A
    // key may repeat (two ParentTheme1 lines), so parse it by hand rather
    // than with QSettings, which would keep only one.
    QFile file(directory + "/theme.ini");
    QString text;
    if (file.open(QIODevice::ReadOnly)) {
        const QByteArray raw = file.readAll();
        text = raw.startsWith("\xff\xfe") ? QString::fromUtf16(reinterpret_cast<const char16_t *>(raw.constData() + 2), (raw.size() - 2) / 2)
                                          : QString::fromUtf8(raw.startsWith("\xef\xbb\xbf") ? raw.mid(3) : raw);
    }
    QHash<QString, QString> values;
    for (QString line : text.split('\n')) {
        line = line.section(';', 0, 0).trimmed();
        const int eq = line.indexOf('=');
        if (line.startsWith('[') || eq < 1)
            continue;
        const QString key = line.left(eq).trimmed(), value = line.mid(eq + 1).trimmed();
        if (key.startsWith("ParentTheme"))
            s.parents << value;
        else
            values.insert(key.toLower(), value);
    }
    auto color = [&](const char *a, const char *b, const char *fallback) {
        QString v = values.value(a, values.value(b));
        if (v.startsWith("0x", Qt::CaseInsensitive) && v.size() >= 8)
            return QString("#" + v.mid(2, 6).toLower());
        return QString(fallback);
    };
    s.colors = {
        {"labelText", color("labeltext", "labeltext", "#000000")},
        {"buttonText", color("buttontext", "buttontext", "#000000")},
        {"listText1", color("listtext1", "listtext1", "#000000")},
        {"listText2", color("listtext2", "listtext2", "#000000")},
        {"listBg1", color("listbg1", "listbk1", "#ffffff")},
        {"listBg2", color("listbg2", "listbk2", "#f8f8f8")},
        {"listLine1", color("listline1", "listline1", "#e0e0e0")},
        {"listLine2", color("listline2", "listline2", "#f0f0f0")},
        {"glass", color("glass", "glass", "#ffffff")},
        {"glassAlpha", values.value("glassalpha", "128").toInt() / 255.0},
    };
    s.colors["dark"] = QColor(s.colors.value("labelText").toString()).lightnessF() > 0.5;
    s.colors["window"] = s.colors.value("glass");
    s.position = values.value("position", "0").toInt() == 1 ? 1 : 0;
    s.author = values.value("author");
    s.title = prettyTitle(s.id, s.edition);
    return s;
}

void SkinManager::rescan() {
    m_skins.clear();
    m_imageCache.clear();
    Skin dark{"builtin:dark", {}, {}, tr("Dark"), {}, {}, builtinColors(true), -1, true};
    Skin light{"builtin:light", {}, {}, tr("Light"), {}, {}, builtinColors(false), -1, true};
    m_skins << dark << light;

    // The user's folder, then system-wide ones (/usr/share/linuxdiskinfo/
    // themes) unless a test gave a folder of its own.
    QStringList dirs{m_directory};
    if (m_systemThemes)
        for (const auto &d : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
            dirs << d + "/linuxdiskinfo/themes";
    dirs.removeDuplicates();
    QSet<QString> seen;
    for (const auto &dir : dirs) {
        const auto entries = QDir(dir).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase);
        for (const auto &e : entries) {
            if (seen.contains(e.fileName()) || !QFileInfo::exists(e.filePath() + "/theme.ini"))
                continue;
            seen.insert(e.fileName());
            m_skins << readTheme(e.filePath());
        }
    }
    emit skinsChanged();
    makeThumbnails();
    if (!m_current.isEmpty() && !find(m_current))
        setCurrent("builtin:dark");
}

const SkinManager::Skin *SkinManager::find(const QString &id) const {
    for (const auto &s : m_skins)
        if (s.id == id)
            return &s;
    return nullptr;
}

const SkinManager::Skin &SkinManager::skin() const {
    const Skin *s = find(m_current);
    return s ? *s : m_skins.first();
}

// The theme, its parents in order, then the edition's original theme: a
// variant often ships only the pictures it changes.
QStringList SkinManager::chain(const Skin &s) const {
    QStringList dirs{s.directory};
    QStringList queue = s.parents;
    if (!s.edition.isEmpty())
        queue << s.edition;
    while (!queue.isEmpty()) {
        const Skin *p = find(queue.takeFirst());
        if (p && !p->builtin && !dirs.contains(p->directory)) {
            dirs << p->directory;
            queue << p->parents;
        }
    }
    return dirs;
}

QString SkinManager::findImage(const Skin &s, const QStringList &bases) const {
    if (s.builtin)
        return {};
    const QString key = s.id + '\n' + bases.join('|');
    if (auto it = m_imageCache.constFind(key); it != m_imageCache.constEnd())
        return *it;
    QString found;
    for (const auto &dir : chain(s)) {
        for (const auto &base : bases)
            if (found.isEmpty())
                found = bestImage(dir, base);
        if (!found.isEmpty())
            break;
    }
    const QString url = found.isEmpty() ? QString() : QUrl::fromLocalFile(found).toString();
    m_imageCache.insert(key, url);
    return url;
}

// For pictures named after the edition (ShizukuBackground, KureiKeiCopyright)
// that third-party themes may name after themselves.
QString SkinManager::findPattern(const Skin &s, const QString &suffix) const {
    QStringList bases;
    if (!s.edition.isEmpty())
        bases << s.edition + suffix;
    for (const auto &dir : chain(s)) {
        const auto files = QDir(dir).entryList({"*" + suffix + "-*.png"}, QDir::Files);
        for (const auto &f : files)
            bases << f.section(suffix + "-", 0, 0) + suffix;
    }
    bases << suffix;
    bases.removeDuplicates();
    return findImage(s, bases);
}

QString SkinManager::image(const QString &base, const QString &) const { return findImage(skin(), {base}); }
QString SkinManager::background() const { return findPattern(skin(), "Background"); }
QString SkinManager::copyright() const { return findPattern(skin(), "Copyright"); }

int SkinManager::characterPosition() const {
    return skin().builtin || background().isEmpty() ? -1 : skin().position;
}

QString SkinManager::title() const {
    const Skin &s = skin();
    return s.edition.isEmpty() ? s.title : prettyTitle(s.edition, {}) + " – " + s.title;
}

QVariantList SkinManager::skins() const {
    QVariantList out;
    for (const auto &s : m_skins) {
        QVariantMap m{{"id", s.id}, {"title", s.title}, {"builtin", s.builtin}, {"position", s.position},
                      {"edition", s.builtin ? tr("Built-in") : s.edition.isEmpty() ? tr("Other") : prettyTitle(s.edition, {})},
                      {"thumbnail", m_thumbs.value(s.id)}, {"window", s.colors.value("window")},
                      {"text", s.colors.value("labelText")}};
        out << m;
    }
    return out;
}

QVariantList SkinManager::editions() const {
    QVariantList out;
    for (const auto &e : Editions)
        out << QVariantMap{{"id", e.id}, {"title", e.title}, {"size", e.size}};
    return out;
}

void SkinManager::setCurrent(const QString &id) {
    if (id == m_current || !find(id))
        return;
    m_current = id;
    QSettings settings(m_settingsFile, QSettings::IniFormat);
    settings.setValue("skin", id);
    emit currentChanged();
}

void SkinManager::next() {
    for (int i = 0; i < m_skins.size(); ++i)
        if (m_skins[i].id == m_current)
            return setCurrent(m_skins[(i + 1) % m_skins.size()].id);
}

void SkinManager::previous() {
    for (int i = 0; i < m_skins.size(); ++i)
        if (m_skins[i].id == m_current)
            return setCurrent(m_skins[(i + m_skins.size() - 1) % m_skins.size()].id);
}

// -- thumbnails -----------------------------------------------------------------

// Backgrounds are 3000×3000 PNGs, too slow to decode for a picker with sixty
// of them, so each gets a small JPEG of its character half, made once in the
// background and kept in the cache folder.
void SkinManager::makeThumbnails() {
    const QString cache = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/linuxdiskinfo/thumbs";
    QDir().mkpath(cache);
    QList<QPair<QString, QPair<QString, QString>>> todo; // id -> (background, thumb)
    for (const auto &s : std::as_const(m_skins)) {
        if (s.builtin)
            continue;
        const QString bg = QUrl(findPattern(s, "Background")).toLocalFile();
        if (bg.isEmpty())
            continue;
        const QString thumb = cache + "/" + s.id + ".jpg";
        if (QFileInfo(thumb).exists() && QFileInfo(thumb).lastModified() >= QFileInfo(bg).lastModified())
            m_thumbs.insert(s.id, QUrl::fromLocalFile(thumb).toString());
        else
            todo.append({s.id, {bg, thumb}});
    }
    if (todo.isEmpty())
        return;
    auto *watcher = new QFutureWatcher<void>(this);
    connect(watcher, &QFutureWatcher<void>::finished, this, [this, watcher, todo] {
        watcher->deleteLater();
        for (const auto &t : todo)
            if (QFileInfo::exists(t.second.second))
                m_thumbs.insert(t.first, QUrl::fromLocalFile(t.second.second).toString());
        emit skinsChanged();
    });
    QHash<QString, int> positions;
    for (const auto &s : std::as_const(m_skins))
        positions.insert(s.id, s.position);
    watcher->setFuture(QtConcurrent::run([todo, positions] {
        for (const auto &t : todo) {
            QImage image(t.second.first);
            if (image.isNull())
                continue;
            // The character fills about a third of the square background.
            const int side = image.width() * 45 / 100;
            const int x = positions.value(t.first) == 1 ? image.width() - side : 0;
            image.copy(x, 0, side, int(side * 1.25)).scaledToWidth(240, Qt::SmoothTransformation)
                .save(t.second.second, "JPG", 88);
        }
    }));
}

// -- getting themes ---------------------------------------------------------------

int SkinManager::installThemes(const QString &source, const QString &themesDirectory) {
    // A theme is any folder with a theme.ini, wherever it sits in the
    // download (CdiResource/themes/X, themes/X, or X itself).
    QStringList found;
    if (QFileInfo::exists(source + "/theme.ini"))
        found << source;
    QDirIterator it(source, {"theme.ini"}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext())
        found << QFileInfo(it.next()).absolutePath();
    found.removeDuplicates();

    int copied = 0;
    for (const auto &dir : found) {
        const QString name = QFileInfo(dir).fileName();
        const QString target = themesDirectory + "/" + name;
        const QString staging = target + ".part";
        QDir(staging).removeRecursively();
        QDir().mkpath(staging);
        bool ok = true;
        const auto files = QDir(dir).entryInfoList(QDir::Files);
        for (const auto &f : files)
            ok = ok && QFile::copy(f.filePath(), staging + "/" + f.fileName());
        if (!ok) {
            QDir(staging).removeRecursively();
            continue;
        }
        // Swap the finished copy in, so a theme is never half there.
        QDir(target).removeRecursively();
        if (QDir().rename(staging, target))
            ++copied;
    }
    return copied;
}

bool SkinManager::importPath(const QString &input) {
    const QString path = input.startsWith("file:") ? QUrl(input).toLocalFile() : input;
    if (busy())
        return false;
    if (QFileInfo(path).isDir()) {
        const int n = installThemes(path, m_directory);
        rescan();
        emit message(n ? tr("%n themes added.", "", n) : tr("No CrystalDiskInfo themes found in %1.").arg(path));
        return n > 0;
    }
    if (path.endsWith(".zip", Qt::CaseInsensitive) && QFileInfo::exists(path)) {
        m_job = "import";
        extract(path, QFileInfo(path).fileName());
        return true;
    }
    emit message(tr("Drop a CrystalDiskInfo zip or theme folder."));
    return false;
}

void SkinManager::extract(const QString &zip, const QString &label) {
    m_jobText = tr("Unpacking %1…").arg(label);
    m_progress = -1;
    emit jobChanged();
    auto *tmp = new QTemporaryDir(m_directory + "/../unpack-XXXXXX");
    auto *process = new QProcess(this);
    m_process = process;
    // bsdtar (libarchive) reads zip files and is on every desktop distro;
    // only the themes and the licence notes are unpacked.
    process->setProgram(QStandardPaths::findExecutable("bsdtar").isEmpty() ? "unzip" : "bsdtar");
    if (process->program() == "bsdtar")
        process->setArguments({"-xf", zip, "-C", tmp->path(), "--include", "*themes/*", "--include", "*License/*",
                               "--include", "*ReadMe*"});
    else
        process->setArguments({"-qo", zip, "*themes/*", "*License/*", "*ReadMe*", "-d", tmp->path()});
    connect(process, &QProcess::finished, this, [this, process, tmp, zip](int code) {
        process->deleteLater();
        const bool downloaded = m_job == "download";
        const int n = code == 0 ? installThemes(tmp->path(), m_directory) : 0;
        // Keep the editions' own notes next to their themes, for the credits.
        QDirIterator notes(tmp->path(), {"ReadMe*.txt", "COPYRIGHT.txt"}, QDir::Files, QDirIterator::Subdirectories);
        QDir().mkpath(m_directory + "/../notes");
        while (notes.hasNext()) {
            const QString f = notes.next();
            QFile::remove(m_directory + "/../notes/" + QFileInfo(f).fileName());
            QFile::copy(f, m_directory + "/../notes/" + QFileInfo(f).fileName());
        }
        delete tmp;
        if (downloaded)
            QFile::remove(zip);
        rescan();
        finishJob(n ? tr("%n themes added.", "", n) : tr("Unpacking failed: no themes in the archive."));
    });
    connect(process, &QProcess::errorOccurred, this, [this, process, tmp](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        process->deleteLater();
        delete tmp;
        finishJob(tr("Unpacking needs bsdtar or unzip."));
    });
    process->start();
}

void SkinManager::download(const QString &edition) {
    if (busy())
        return;
    const Edition *e = nullptr;
    for (const auto &candidate : Editions)
        if (edition == candidate.id)
            e = &candidate;
    if (!e)
        return;
    m_job = "download";
    m_progress = -1;
    m_jobText = tr("Looking for the newest %1…").arg(e->title);
    emit jobChanged();

    // SourceForge's feed lists the newest files first; take the newest
    // version that has this edition's zip, else the version known here.
    const QString file = e->file, title = e->title;
    QNetworkRequest feed(QUrl("https://sourceforge.net/projects/crystaldiskinfo/rss?limit=60"));
    feed.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    m_reply = m_network.get(feed);
    connect(m_reply, &QNetworkReply::finished, this, [this, file, title, reply = m_reply.data()] {
        reply->deleteLater();
        if (m_job != "download")
            return;
        QString version = KnownVersion;
        const auto m = QRegularExpression("/(\\d+\\.\\d+\\.\\d+)/CrystalDiskInfo[0-9_]+" + file + "\\.zip")
                           .match(QString::fromUtf8(reply->readAll()));
        if (m.hasMatch())
            version = m.captured(1);
        const QString name = QString("CrystalDiskInfo%1%2.zip").arg(QString(version).replace('.', '_'), file);
        const QUrl url("https://downloads.sourceforge.net/project/crystaldiskinfo/" + version + "/" + name);

        const QString zip = m_directory + "/../" + name;
        auto *out = new QFile(zip + ".part", this);
        if (!out->open(QIODevice::WriteOnly)) {
            delete out;
            return finishJob(tr("Cannot write %1.").arg(zip));
        }
        QNetworkRequest request(url);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        request.setHeader(QNetworkRequest::UserAgentHeader, "linuxdiskinfo");
        m_reply = m_network.get(request);
        m_jobText = tr("Downloading %1 %2…").arg(title, version);
        emit jobChanged();
        connect(m_reply, &QNetworkReply::readyRead, this, [this, out] { out->write(m_reply->readAll()); });
        connect(m_reply, &QNetworkReply::downloadProgress, this, [this, title, version](qint64 got, qint64 total) {
            m_progress = total > 0 ? double(got) / total : -1;
            m_jobText = tr("Downloading %1 %2… %3 MB").arg(title, version).arg(got / 1000000);
            emit jobChanged();
        });
        connect(m_reply, &QNetworkReply::finished, this, [this, out, zip, name] {
            auto *r = m_reply.data();
            r->deleteLater();
            out->write(r->readAll());
            out->close();
            const bool ok = r->error() == QNetworkReply::NoError && out->size() > 1000000;
            delete out;
            if (!ok) {
                QFile::remove(zip + ".part");
                return finishJob(r->error() == QNetworkReply::OperationCanceledError ? tr("Download cancelled.")
                                                                                      : tr("Download failed: %1").arg(r->errorString()));
            }
            QFile::remove(zip);
            QFile::rename(zip + ".part", zip);
            extract(zip, name);
        });
    });
}

void SkinManager::cancel() {
    if (m_reply)
        m_reply->abort();
    else if (m_process)
        m_process->kill();
}

void SkinManager::finishJob(const QString &text) {
    m_job.clear();
    m_jobText.clear();
    m_progress = 0;
    emit jobChanged();
    emit message(text);
}
