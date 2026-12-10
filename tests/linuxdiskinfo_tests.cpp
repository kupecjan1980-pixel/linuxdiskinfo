#include <QDir>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QtTest>

#include "health.h"
#include "skins.h"
#include "theme.h"
#include "translator.h"

using Health::AtaAttribute;

class LinuxDiskInfoTests : public QObject {
    Q_OBJECT

private slots:
    void healthyAtaDiskIsGood()
    {
        const QList<AtaAttribute> a{{5, "reallocated-sector-count", 0, 100, 100, 5, 0, 3},
                                    {9, "power-on-hours", 0, 40, 40, 0, 26657LL * 3600000, 2}};
        QCOMPARE(Health::ataStatus(a, false, false), QString("good"));
        QCOMPARE(Health::rawText(a[1]), QLocale().toString(26657) + " h");
    }

    void reallocatedSectorsAreCaution()
    {
        const QList<AtaAttribute> a{{5, "reallocated-sector-count", 0, 100, 100, 5, 8, 3}};
        QCOMPARE(Health::ataStatus(a, false, false), QString("caution"));
    }

    void attributeAtThresholdIsBad()
    {
        const QList<AtaAttribute> a{{1, "raw-read-error-rate", 0, 62, 62, 62, 0, 1}};
        QCOMPARE(Health::ataStatus(a, false, false), QString("bad"));
        QCOMPARE(Health::ataStatus({}, true, false), QString("bad"));
        QCOMPARE(Health::ataStatus({}, false, false), QString("unknown"));
    }

    void wornSsdIsCaution()
    {
        const QList<AtaAttribute> a{{231, "", 0, 9, 9, 0, 9, 1}};
        QCOMPARE(Health::ataLife(a), 9);
        QCOMPARE(Health::ataStatus(a, false, true), QString("caution"));
    }

    void nvmeRules()
    {
        QCOMPARE(Health::nvmeStatus({}, 100, 10, 0, 99), QString("good"));
        QCOMPARE(Health::nvmeStatus({"temperature"}, 100, 10, 0, 99), QString("caution"));
        QCOMPARE(Health::nvmeStatus({"readonly"}, 100, 10, 0, 99), QString("bad"));
        QCOMPARE(Health::nvmeStatus({}, 5, 10, 0, 99), QString("bad"));
        QCOMPARE(Health::nvmeStatus({}, 100, 10, 3, 99), QString("caution"));
    }

    void temperatureLimitsDependOnKind()
    {
        QCOMPARE(Health::temperatureStatus(52, Health::Kind::Hdd), QString("caution"));
        QCOMPARE(Health::temperatureStatus(52, Health::Kind::Ssd), QString("good"));
        QCOMPARE(Health::temperatureStatus(85, Health::Kind::Nvme, 83, 85), QString("bad"));
        QCOMPARE(Health::temperatureStatus(0, Health::Kind::Nvme), QString("unknown"));
    }

    void attributeNamesReadWell()
    {
        QCOMPARE(Health::attributeName(5, "reallocated-sector-count"), QString("Reallocated Sector Count"));
        QCOMPARE(Health::attributeName(170, "attribute-170"), QString("Vendor Specific"));
        QCOMPARE(Health::attributeName(194, "temperature-celsius-2"), QString("Temperature"));
    }

    void themeIniIsParsed()
    {
        QTemporaryDir dir;
        const QString theme = dir.path() + "/AoiNight";
        QDir().mkpath(theme);
        write(theme + "/theme.ini", "\xef\xbb\xbf[Info]\r\nParentTheme1=Aoi\r\nParentTheme1=Base\r\n[Color];RGB\r\n"
                                    "LabelText=0xFFFFFF;\r\nListBk1=0x202020;\r\n[Alpha]\r\nGlassAlpha=128;\r\n"
                                    "[Character]\r\nPosition=1;\r\n");
        const auto s = SkinManager::readTheme(theme);
        QCOMPARE(s.edition, QString("Aoi"));
        QCOMPARE(s.parents, QStringList({"Aoi", "Base"}));
        QCOMPARE(s.colors.value("labelText").toString(), QString("#ffffff"));
        QCOMPARE(s.colors.value("listBg1").toString(), QString("#202020"));
        QVERIFY(s.colors.value("dark").toBool());
        QCOMPARE(s.position, 1);
        QVERIFY(qAbs(s.colors.value("glassAlpha").toDouble() - 128 / 255.0) < 0.001);
    }

    void titlesAreReadable()
    {
        QCOMPARE(SkinManager::prettyTitle("ShizukuMaidCool", "Shizuku"), QString("Maid Cool"));
        QCOMPARE(SkinManager::prettyTitle("Shizuku", "Shizuku"), QString("Original"));
        QCOMPARE(SkinManager::prettyTitle("KureiKei~maru", "KureiKei"), QString("Original · maru"));
        QCOMPARE(SkinManager::prettyTitle("Shizuku7thAnniversary", "Shizuku"), QString("7th Anniversary"));
        QCOMPARE(SkinManager::prettyTitle("ShizukuLiteratureGirlwithGlasses", "Shizuku"),
                 QString("Literature Girl with Glasses"));
    }

    void sharpestPictureWins()
    {
        QTemporaryDir dir;
        write(dir.path() + "/diskGood-100.png", "x");
        write(dir.path() + "/diskGood-300.png", "x");
        QCOMPARE(SkinManager::bestImage(dir.path(), "diskGood"), dir.path() + "/diskGood-300.png");
        QVERIFY(SkinManager::bestImage(dir.path(), "diskBad").isEmpty());
    }

    void variantsBorrowFromTheirParents()
    {
        QTemporaryDir dir;
        const QString themes = dir.path() + "/themes";
        QDir().mkpath(themes + "/Shizuku");
        QDir().mkpath(themes + "/ShizukuIdol");
        write(themes + "/Shizuku/theme.ini", "[Color]\nLabelText=0x000000;\n");
        write(themes + "/Shizuku/diskStatusGood-300.png", "x");
        write(themes + "/ShizukuIdol/theme.ini", "[Color]\nLabelText=0x000000;\n");
        QImage(30, 30, QImage::Format_RGB32).save(themes + "/ShizukuIdol/ShizukuBackground-300.png");

        SkinManager skins(themes, dir.path() + "/settings.ini");
        QCOMPARE(skins.current(), QString("Shizuku"));
        skins.setCurrent("ShizukuIdol");
        QVERIFY(skins.image("diskStatusGood").endsWith("/Shizuku/diskStatusGood-300.png"));
        QVERIFY(skins.background().endsWith("/ShizukuIdol/ShizukuBackground-300.png"));
        QCOMPARE(skins.characterPosition(), 0);

        // The choice survives a restart.
        SkinManager again(themes, dir.path() + "/settings.ini");
        QCOMPARE(again.current(), QString("ShizukuIdol"));
    }

    void builtinSkinHasNoPictures()
    {
        QTemporaryDir dir;
        SkinManager skins(dir.path() + "/themes", dir.path() + "/settings.ini");
        QCOMPARE(skins.current(), QString("builtin:dark"));
        QVERIFY(skins.builtin());
        QCOMPARE(skins.characterPosition(), -1);
        QVERIFY(skins.image("diskStatusGood").isEmpty());
        skins.next();
        QCOMPARE(skins.current(), QString("builtin:light"));
    }

    void themesAreFoundAnywhereInADownload()
    {
        QTemporaryDir dir;
        const QString theme = dir.path() + "/src/CdiResource/themes/AoiLight";
        QDir().mkpath(theme);
        write(theme + "/theme.ini", "[Color]\n");
        write(theme + "/AoiBackground-300.png", "x");
        QCOMPARE(SkinManager::installThemes(dir.path() + "/src", dir.path() + "/out"), 1);
        QVERIFY(QFile::exists(dir.path() + "/out/AoiLight/AoiBackground-300.png"));
        QVERIFY(!QFile::exists(dir.path() + "/out/AoiLight.part"));
    }

    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
    }

    void translatorFollowsTheLanguageFile()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "cs\n");
        write(dir.path() + "/cs.json", R"({"Good": "Dobrý"})");
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "Good"), QString("Dobrý"));
        QVERIFY(translator.translate("Main", "Bad").isNull());
    }

    void czechCatalogParses()
    {
        QFile file(QFINDTESTDATA("../src/i18n/cs.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QJsonParseError error;
        QJsonDocument::fromJson(file.readAll(), &error);
        QCOMPARE(error.error, QJsonParseError::NoError);
    }

private:
    static void write(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
};

QTEST_MAIN(LinuxDiskInfoTests)
#include "linuxdiskinfo_tests.moc"
