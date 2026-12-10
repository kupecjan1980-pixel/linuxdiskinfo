// linuxdiskinfo — disk health at a glance, in CrystalDiskInfo's anime themes.

#include <QGuiApplication>
#include <QFileInfo>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTextStream>
#include <QTimer>
#include <QUrl>

#include "disks.h"
#include "skins.h"
#include "theme.h"
#include "translator.h"

static const char *Version = "0.1.0";

static int usage(QTextStream &out) {
    out << "LinuxDiskInfo Anime Edition " << Version << "\n\n"
        << "  linuxdiskinfo [open] [--disk N] [--themes]\n"
        << "                                     open the window (on drive N, or the theme picker)\n"
        << "  linuxdiskinfo list [--json]        print every drive's health\n"
        << "  linuxdiskinfo themes [--json]      list installed themes\n"
        << "  linuxdiskinfo themes download <Shizuku|KureiKei|Aoi>\n"
        << "  linuxdiskinfo themes import <zip or folder>\n";
    return 0;
}

static int list(bool json) {
    DiskMonitor monitor;
    QTextStream out(stdout);
    if (!monitor.error().isEmpty() && monitor.disks().isEmpty()) {
        QTextStream(stderr) << monitor.error() << "\n";
        return 1;
    }
    if (json) {
        QJsonArray array;
        for (const auto &d : monitor.disks())
            array << QJsonObject::fromVariantMap(d.toMap());
        out << QJsonDocument(array).toJson();
        return 0;
    }
    bool bad = false;
    for (const auto &v : monitor.disks()) {
        const auto d = v.toMap();
        const int life = d.value("life").toInt(), temp = d.value("temperature").toInt();
        out << d.value("health").toString().toUpper().leftJustified(8)
            << (life >= 0 ? QString("%1 %").arg(life) : QString("-")).leftJustified(6)
            << (temp > 0 ? QString("%1 °C").arg(temp) : QString("-")).leftJustified(7)
            << d.value("model").toString() << "  " << d.value("size").toString()
            << "  " << d.value("device").toString() << "  " << d.value("mountText").toString() << "\n";
        bad = bad || d.value("health") == "bad";
    }
    return bad ? 1 : 0;
}

static int themes(QGuiApplication &app, const QStringList &args) {
    SkinManager skins;
    QTextStream out(stdout), err(stderr);
    QObject::connect(&skins, &SkinManager::message, &app, [&](const QString &text) { err << text << "\n"; err.flush(); });
    const QString command = args.value(2);
    if (command == "download" || command == "import") {
        if (args.size() < 4)
            return usage(err), 1;
        if (command == "download")
            skins.download(args.value(3));
        else if (!skins.importPath(QFileInfo(args.value(3)).absoluteFilePath()))
            return 1;
        if (!skins.busy())
            return command == "import" ? 0 : (err << "Unknown edition " << args.value(3) << "\n", 1);
        QObject::connect(&skins, &SkinManager::jobChanged, &app, [&] {
            if (!skins.busy())
                app.quit();
        });
        return app.exec();
    }
    if (args.contains("--json")) {
        QJsonArray array;
        for (const auto &s : skins.skins())
            array << QJsonObject::fromVariantMap(s.toMap());
        out << QJsonDocument(array).toJson();
        return 0;
    }
    for (const auto &v : skins.skins()) {
        const auto s = v.toMap();
        out << (s.value("id") == skins.current() ? "* " : "  ") << s.value("id").toString().leftJustified(42)
            << s.value("edition").toString() << " – " << s.value("title").toString() << "\n";
    }
    return 0;
}

int main(int argc, char *argv[]) {
    // Options without a command (--disk 2) belong to the window.
    QString command = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString("open");
    if (command == "-h" || command == "--help")
        command = "help";
    else if (command.startsWith('-'))
        command = "open";
    if (command != "open" || qEnvironmentVariableIsSet("LINUXDISKINFO_SNAPSHOT"))
        qputenv("QT_QPA_PLATFORM", "offscreen");

    QGuiApplication app(argc, argv);
    app.setApplicationName("linuxdiskinfo");
    app.setApplicationVersion(Version);
    app.setDesktopFileName("linuxdiskinfo");
    app.setWindowIcon(QIcon::fromTheme("linuxdiskinfo"));

    Translator translator;
    app.installTranslator(&translator);

    const QStringList args = app.arguments();
    if (command == "list")
        return list(args.contains("--json"));
    if (command == "themes")
        return themes(app, args);
    if (command != "open") {
        QTextStream out(stdout);
        return usage(out), command == "help" || command == "--help" || command == "-h" ? 0 : 1;
    }

    QQuickStyle::setStyle("Material");
    Theme theme;
    DiskMonitor monitor;
    SkinManager skins;

    // open --disk N starts on the Nth drive (from 1).
    if (const int i = args.indexOf("--disk"); i > 0)
        monitor.setCurrent(args.value(i + 1).toInt() - 1);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("monitor", &monitor);
    engine.rootContext()->setContextProperty("skins", &skins);
    engine.rootContext()->setContextProperty("appVersion", QString(Version));
    engine.rootContext()->setContextProperty("startWithThemes", args.contains("--themes"));
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    // Fresh numbers shortly after the window is up, without delaying it.
    QTimer::singleShot(1500, &monitor, [&] { monitor.refresh(true); });

    // LINUXDISKINFO_SNAPSHOT=file.png saves the window two seconds after it
    // opens and quits: how the README screenshots and visual checks are made.
    const QString snapshot = qEnvironmentVariable("LINUXDISKINFO_SNAPSHOT");
    if (!snapshot.isEmpty())
        QTimer::singleShot(qEnvironmentVariableIntValue("LINUXDISKINFO_SNAPSHOT_DELAY") ?: 2500, &app, [&] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first()))
                window->grabWindow().save(snapshot);
            app.quit();
        });
    return app.exec();
}
