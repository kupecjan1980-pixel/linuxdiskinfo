#include <QDir>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QtTest>

#include "flash.h"
#include "hardware.h"
#include "health.h"
#include "skins.h"
#include "theme.h"
#include "translator.h"
#include "updater.h"
#include "usbbridge.h"

using Health::AtaAttribute;

class LinuxDiskInfoTests : public QObject {
    Q_OBJECT

private slots:
    void flashSdCardInSlot() {
        QTemporaryDir dir;
        const QString block = dir.path() + "/mmcblk0";
        QVERIFY(QDir().mkpath(block + "/device"));
        QByteArray ssr(64, '\0');
        ssr[0] = char(0x80); ssr[8] = 4; ssr[14] = 0x30; ssr[15] = 30; ssr[21] = 2;
        write(block + "/device/type", "SD\n");
        write(block + "/device/manfid", "0x000003\n");
        write(block + "/device/name", "SN256\n");
        write(block + "/device/date", "05/2024\n");
        write(block + "/device/ssr", ssr.toHex());
        write(block + "/device/scr", "0205848300000000\n");
        write(block + "/ro", "0\n");
        const auto i = Flash::describe(block, true, 256000000000ull);
        QCOMPARE(i.type, Flash::Type::Sd);
        QCOMPARE(i.model, QString("SanDisk SN256"));
        QCOMPARE(i.features, QStringList({"Class 10", "UHS U3", "V30", "A2", "Removable"}));
        QVERIFY(i.standard.endsWith("SDXC"));
        QCOMPARE(i.health, QString("unknown"));
        QVERIFY(std::any_of(i.rows.begin(), i.rows.end(), [](const Flash::Row &r) { return r.value == "05/2024"; }));
        QVERIFY(std::any_of(i.rows.begin(), i.rows.end(), [](const Flash::Row &r) { return r.value == "30 MB/s"; }));
        write(block + "/ro", "1\n");
        QCOMPARE(Flash::describe(block, true, 256000000000ull).health, QString("caution"));
    }
    void flashSdVersions() {
        QCOMPARE(Flash::sdVersion("0235800000000000"), QString("3.0"));
        QCOMPARE(Flash::sdVersion("0235000000000000"), QString("2.0"));
        QCOMPARE(Flash::sdVersion("0235844000000000"), QString("5.x"));
        QCOMPARE(Flash::sdVersion("0235848000000000"), QString("6.x"));
        QVERIFY(Flash::sdVersion("").isEmpty());
        QVERIFY(Flash::sdClasses("00").isEmpty());
    }
    void flashEmmcWear() {
        QCOMPARE(Flash::emmcStatus("0x01 0x02", "0x01"), QString("good"));
        QCOMPARE(Flash::emmcStatus("0x01 0x0a", "0x01"), QString("caution"));
        QCOMPARE(Flash::emmcStatus("0x01 0x01", "0x02"), QString("caution"));
        QCOMPARE(Flash::emmcStatus("0x0b 0x01", "0x01"), QString("bad"));
        QCOMPARE(Flash::emmcStatus("0x00 0x00", "0x00"), QString("unknown"));
        QCOMPARE(Flash::emmcStatus("", ""), QString("unknown"));
    }
    void flashUsbStickAndReader() {
        QTemporaryDir dir;
        write(dir.path() + "/usb.ids", "0781  SanDisk Corp.\n\t5581  Ultra\n14cd  Super Top\n\t1212  microSD card reader (SY-T18)\n");
        auto make = [&](const QString &name, const QByteArray &vid, const QByteArray &pid, const QByteArray &speed, const QByteArray &version) {
            const QString usb = dir.path() + "/devices/usb1/" + name, block = dir.path() + "/block/" + name;
            QDir().mkpath(usb + "/host0/0:0:0:0");
            QDir().mkpath(block);
            write(usb + "/idVendor", vid); write(usb + "/idProduct", pid); write(usb + "/speed", speed); write(usb + "/version", version);
            QFile::link(usb + "/host0/0:0:0:0", block + "/device");
            return block;
        };
        const QString ids = dir.path() + "/usb.ids";
        const auto stick = Flash::describe(make("sdc", "0781", "5581", "5000", " 3.20"), true, 15401484288ull, ids);
        QCOMPARE(stick.type, Flash::Type::UsbStick);
        QCOMPARE(stick.model, QString("SanDisk Ultra"));
        QCOMPARE(stick.standard, QString("USB 3.2"));
        const auto reader = Flash::describe(make("sdb", "14cd", "1212", "480", " 2.00"), true, 64021856256ull, ids);
        QCOMPARE(reader.type, Flash::Type::UsbReader);
        QVERIFY(reader.model.contains("SDXC"));
        QVERIFY(reader.link.contains("USB 2"));
        // A fixed USB disk is not flash media.
        QCOMPARE(Flash::describe(make("sdd", "0781", "5581", "5000", " 3.20"), false, 1000000000000ull, ids).type, Flash::Type::None);
    }

    void usbBridgePagesParse() {
        // Identify Controller and SMART log as a JMicron bridge returns them.
        QByteArray id(4096, '\0'), smart(512, '\0');
        auto put = [](QByteArray &b, int at, const QByteArray &text, int width) {
            b.replace(at, width, text.leftJustified(width, ' '));
        };
        auto le = [](QByteArray &b, int at, quint64 v, int bytes) {
            for (int i = 0; i < bytes; ++i) b[at + i] = char(v >> (8 * i));
        };
        put(id, 4, "SERIAL0001", 20);
        put(id, 24, "Example NVMe 1TB", 40);
        put(id, 64, "FW01", 8);
        le(id, 80, 0x10400, 4);          // NVMe 1.4
        le(id, 266, 343, 2);             // warning 70 °C
        le(id, 520, 0x4, 2);             // Dataset Management = TRIM
        id[525] = 1;                     // volatile write cache
        smart[0] = 0x2;                  // temperature warning
        le(smart, 1, 304, 2);            // 31 °C
        smart[3] = 100; smart[4] = 5; smart[5] = 8;
        le(smart, 48, 1000, 8);          // 1000 data units written
        le(smart, 128, 4242, 8);         // power-on hours
        const QVariantMap m = UsbBridge::parse(id, smart);
        QCOMPARE(m.value("model").toString(), QString("Example NVMe 1TB"));
        QCOMPARE(m.value("serial").toString(), QString("SERIAL0001"));
        QCOMPARE(m.value("firmware").toString(), QString("FW01"));
        QCOMPARE(m.value("nvmeRevision").toString(), QString("1.4"));
        QCOMPARE(m.value("temperature").toInt(), 304);
        QCOMPARE(m.value("percent_used").toInt(), 8);
        QCOMPARE(m.value("total_data_written").toULongLong(), 512000000ull);
        QCOMPARE(m.value("powerOnHours").toULongLong(), 4242ull);
        QCOMPARE(m.value("warnings").toStringList(), QStringList{"temperature"});
        QVERIFY(m.value("trim").toBool() && m.value("writeCache").toBool());
        // A bridge that answered with zeros is not a drive.
        QVERIFY(UsbBridge::parse(QByteArray(4096, '\0'), smart).isEmpty());
        QVERIFY(UsbBridge::parse(id, QByteArray(100, '\0')).isEmpty());
    }

    void controllerChip() {
        QCOMPARE(Hardware::chipText("InnoGrit IG5216 (Shasta+)"),
                 QString("2× Cortex-R5 525 MHz · TSMC 28 nm · 4 channels %1 MT/s").arg(QLocale().toString(1066)));
        QVERIFY(Hardware::chipText("Silicon Motion SM2267XT").contains("28 nm"));
        QVERIFY(Hardware::chipText("Phison E18").contains("not listed"));
        QVERIFY(Hardware::chipText("Samsung Elpis").isEmpty());
        QVERIFY(Hardware::chipText("").isEmpty());
    }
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

    void translatorIsEnglishUntilAnotherLanguageIsPicked()
    {
        QTemporaryDir dir;
        write(dir.path() + "/cs.json", R"({"Good": "Dobrý"})");
        Translator translator(dir.path() + "/conf/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Good").isNull());
        translator.setLanguage("cs");
        QCOMPARE(translator.language(), QString("cs"));
        QCOMPARE(translator.translate("Main", "Good"), QString("Dobrý"));
    }

    void czechCatalogParses()
    {
        QFile file(QFINDTESTDATA("../src/i18n/cs.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QJsonParseError error;
        QJsonDocument::fromJson(file.readAll(), &error);
        QCOMPARE(error.error, QJsonParseError::NoError);
    }


    void pciNamesNameTheController()
    {
        QTemporaryDir dir;
        write(dir.path() + "/pci.ids", "# comment\n1dbe  INNOGRIT Corporation\n"
                                       "\t5216  NVMe SSD Controller IG5216 [Shasta+] (DRAM-less)\n"
                                       "2646  Kingston Technology Company, Inc.\n"
                                       "\t5017  NV2 NVMe SSD [SM2267XT] (DRAM-less)\n\t\t2646 0001  sub\n");
        const auto innogrit = Hardware::pciNames("0x1dbe", "0x5216", dir.path() + "/pci.ids");
        QCOMPARE(innogrit.first, QString("INNOGRIT Corporation"));
        const auto a = Hardware::fromPci(innogrit.first, innogrit.second);
        QCOMPARE(a.controller, QString("InnoGrit IG5216 (Shasta+)"));
        QCOMPARE(a.dram, QString("None (DRAM-less)"));

        const auto kingston = Hardware::pciNames("0x2646", "0x5017", dir.path() + "/pci.ids");
        const auto b = Hardware::fromPci(kingston.first, kingston.second);
        QCOMPARE(b.controller, QString("Silicon Motion SM2267XT"));
        QCOMPARE(b.product, QString("Kingston NV2"));
        QVERIFY(Hardware::pciNames("0x2646", "0xffff", dir.path() + "/pci.ids").second.isEmpty());
    }

    void identityNamesTheController() {
        QTemporaryDir dir;
        write(dir.path() + "/pci.ids", "1dbe  INNOGRIT Corporation\n\t5216  NVMe SSD Controller IG5216 [Shasta+] (DRAM-less)\n"
                                       "1e4b  MAXIO Technology (Hangzhou) Ltd.\n\t1202  NVMe SSD Controller MAP1202 (DRAM-less)\n");
        const QString ids = dir.path() + "/pci.ids";
        const auto apacer = Hardware::fromIdentity({0x1f99, 0x1f99, "nqn.2014-08.com.maxio:nvme:1202:M.2:X", 16}, ids);
        QCOMPARE(apacer.controller, QString("Maxio MAP1202"));
        QVERIFY(apacer.dram.startsWith("None (DRAM-less)") && apacer.dram.contains("16 MB"));
        QCOMPARE(Hardware::fromIdentity({0x1f99, 0x1f99, "nqn.2014-08.com.maxio:nvme:9999:X", 0}, ids).controller, QString("Maxio MAP9999"));
        QVERIFY(Hardware::fromIdentity({0x1dbe, 0x5216, "", 0}, ids).controller.startsWith("InnoGrit IG5216"));
        QVERIFY(Hardware::fromIdentity({0x1987, 0x1987, "", 0}, ids).controller.startsWith("Phison (the drive"));
        const auto none = Hardware::fromIdentity({0x144d, 0x144d, "nqn.1994-11.com.samsung:nvme:x", 0}, ids);
        QVERIFY(none.controller.isEmpty() && none.dram.isEmpty());
    }
    void databaseMatchesModels()
    {
        const auto hgst = Hardware::fromDatabase("HGST HTS725050A7E630", "GH2ZB550");
        QCOMPARE(hgst.cache, QString("32 MB"));
        QVERIFY(hgst.product.contains("Z7K500"));
        const auto transcend = Hardware::fromDatabase("TS256GMTS430S", "");
        QCOMPARE(transcend.nand, QString("Micron 64-layer TLC"));
        QVERIFY(Hardware::fromDatabase("No Such Drive 9000", "").product.isEmpty());
        // Firmware can narrow an entry down.
        const QByteArray catalog = R"({"drives":[{"model":"^X1","firmware":"^A","nand":"TLC"},{"model":"^X1","nand":"QLC"}]})";
        QCOMPARE(Hardware::fromDatabase("X1", "A12", catalog).nand, QString("TLC"));
        QCOMPARE(Hardware::fromDatabase("X1", "B12", catalog).nand, QString("QLC"));
    }

    void builtinDatabaseIsValid()
    {
        QFile f(":/drives.json");
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray json = f.readAll();
        QVERIFY(Updater::jsonVersion(json) >= 20261210);
        const auto drives = QJsonDocument::fromJson(json).object().value("drives").toArray();
        QVERIFY(drives.size() > 20);
        for (const auto &d : drives)
            QVERIFY2(QRegularExpression(d.toObject().value("model").toString()).isValid(),
                     qPrintable(d.toObject().value("model").toString()));
    }

    void releaseNotesComeFromTheChangelog()
    {
        const QString log = "# Changelog\n\n## 0.2.0 — 2026-12-10\n\n- New\n- Also\n\n## 0.1.0 — 2026-12-09\n\n- First\n";
        QCOMPARE(Updater::notesFor(log, "0.2.0"), QString("- New\n- Also"));
        QCOMPARE(Updater::notesFor(log, "0.1.0"), QString("- First"));
        QVERIFY(Updater::notesFor(log, "9.9.9").isEmpty());
        Updater updater("0.2.0");
        QVERIFY(updater.currentNotes().contains("database"));
    }

    void updateTakesTheBuildForThisQt()
    {
        const QStringList names{"linuxdiskinfo-x86_64-qt6.11", "linuxdiskinfo-x86_64-qt6.12", "linuxdiskinfo-0.2.0.tar.gz"};
        QCOMPARE(Updater::pickAsset(names, "6.12.0"), QString("linuxdiskinfo-x86_64-qt6.12"));
        QCOMPARE(Updater::pickAsset(names, "6.11.2"), QString("linuxdiskinfo-x86_64-qt6.11"));
        QCOMPARE(Updater::pickAsset(names, "6.13.1"), QString("linuxdiskinfo-x86_64-qt6.12"));
        QVERIFY(Updater::pickAsset(names, "6.10.0").isEmpty());
    }

    void dramAndNandSayWhatIsKnown()
    {
        const QByteArray catalog = R"({"drives":[{"model":"^EVO","dram":"LPDDR4","dramSizes":{"500":"512 MB","1000":"1 GB"},
                                       "nand":"Samsung 128-layer TLC"},{"model":"^CHEAP","nand":"3D TLC","dram":"DDR3"}]})";
        auto evo = Hardware::fromDatabase("EVO", "", catalog, 1000204886016ULL);
        QCOMPARE(Hardware::dramText(evo), QString("LPDDR4 · 1 GB"));
        QCOMPARE(Hardware::nandText(evo, true), QString("Samsung 128-layer TLC"));
        auto cheap = Hardware::fromDatabase("CHEAP", "", catalog, 256060514304ULL);
        QCOMPARE(Hardware::dramText(cheap), QString("DDR3 · size not published"));
        QCOMPARE(Hardware::nandText(cheap, true), QString("3D TLC · maker and layers not published"));
        QVERIFY(cheap.known);
        auto unknown = Hardware::fromDatabase("Nobody 1TB", "", catalog, 1000204886016ULL);
        QVERIFY(!unknown.known);
        QCOMPARE(Hardware::nandText(unknown, true), QString("Not published"));
        QVERIFY(Hardware::nandText(unknown, false).isEmpty());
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
