#include <QtTest>
#include <QTemporaryDir>

#include "flamentine_switcher/core/config.h"
#include "flamentine_switcher/core/settings_manager.h"

class ConfigTests : public QObject {
    Q_OBJECT

private slots:
    void defaultsRoundTrip();
    void loadsCustomValues();
    void rfidIsOptInAndPersists();
    void legacyOptionsAreIgnoredAndMinimalConfigIsWritten();
};

void ConfigTests::defaultsRoundTrip() {
    const auto defaults = FlamentineSwitcher::Core::AppConfig::defaults();
    const auto roundTrip = FlamentineSwitcher::Core::AppConfig::fromJsonObject(defaults.toJsonObject());

    QCOMPARE(roundTrip.layouts, defaults.layouts);
    QCOMPARE(roundTrip.defaultLayout, defaults.defaultLayout);
    QCOMPARE(roundTrip.hotkeys.toggleLayout, defaults.hotkeys.toggleLayout);
    QCOMPARE(roundTrip.requireAllowedTargets, defaults.requireAllowedTargets);
    QCOMPARE(roundTrip.rememberLayoutPerWindow, defaults.rememberLayoutPerWindow);
    QCOMPARE(roundTrip.rememberLayoutPerApp, defaults.rememberLayoutPerApp);
}

void ConfigTests::rfidIsOptInAndPersists() {
    using FlamentineSwitcher::Core::AppConfig;
    QVERIFY(!AppConfig::defaults().rfidReaderEnabled);
    QVERIFY(!AppConfig::fromJsonObject({}).rfidReaderEnabled);
    QVERIFY(!AppConfig::fromJsonObject({{QStringLiteral("rfidReaderEnabled"), QStringLiteral("true")}}).rfidReaderEnabled);
    auto config = AppConfig::defaults();
    config.rfidReaderEnabled = true;
    QVERIFY(config.toJsonObject().value(QStringLiteral("rfidReaderEnabled")).toBool());
    QVERIFY(AppConfig::fromJsonObject(config.toJsonObject()).rfidReaderEnabled);
    config.rfidReaderEnabled = false;
    QVERIFY(!AppConfig::fromJsonObject(config.toJsonObject()).rfidReaderEnabled);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    FlamentineSwitcher::Core::SettingsManager manager;
    const auto path = directory.filePath(QStringLiteral("config.json"));
    for (bool enabled : {true, false}) {
        config.rfidReaderEnabled = enabled;
        QVERIFY(manager.exportConfig(path, config));
        const auto loaded = manager.importConfig(path);
        QVERIFY(loaded.has_value());
        QCOMPARE(loaded->rfidReaderEnabled, enabled);
    }
}

void ConfigTests::loadsCustomValues() {
    QJsonObject object{
        {QStringLiteral("notificationsEnabled"), false},
        {QStringLiteral("autoStart"), true},
        {QStringLiteral("conversion"),
         QJsonObject{
             {QStringLiteral("switchLayoutAfterConversion"), false},
         }},
    };

    const auto config = FlamentineSwitcher::Core::AppConfig::fromJsonObject(object);
    QVERIFY(!config.notificationsEnabled);
    QVERIFY(config.autoStart);
    QVERIFY(!config.conversion.switchLayoutAfterConversion);
}

void ConfigTests::legacyOptionsAreIgnoredAndMinimalConfigIsWritten() {
    QJsonObject object{
        {QStringLiteral("enabled"), false},
        {QStringLiteral("rememberLayoutPerWindow"), true},
        {QStringLiteral("requireAllowedTargets"), true},
        {QStringLiteral("notificationsEnabled"), false},
        {QStringLiteral("autoStart"), true},
        {QStringLiteral("conversion"),
         QJsonObject{
             {QStringLiteral("switchLayoutAfterConversion"), false},
         }},
    };

    const auto config = FlamentineSwitcher::Core::AppConfig::fromJsonObject(object);
    QVERIFY(config.enabled);
    QVERIFY(!config.rememberLayoutPerWindow);
    QVERIFY(!config.requireAllowedTargets);
    QVERIFY(!config.notificationsEnabled);
    QVERIFY(config.autoStart);
    QVERIFY(!config.conversion.switchLayoutAfterConversion);

    const QJsonObject written = config.toJsonObject();
    QCOMPARE(written.value(QStringLiteral("version")).toInt(), 2);
    QVERIFY(!written.contains(QStringLiteral("enabled")));
    QVERIFY(!written.contains(QStringLiteral("rememberLayoutPerWindow")));
    QVERIFY(!written.contains(QStringLiteral("requireAllowedTargets")));
    QVERIFY(!written.contains(QStringLiteral("hotkeys")));
    QVERIFY(!written.contains(QStringLiteral("logging")));
    QVERIFY(written.contains(QStringLiteral("notificationsEnabled")));
    QVERIFY(written.contains(QStringLiteral("autoStart")));
    QVERIFY(written.contains(QStringLiteral("conversion")));
}

QTEST_APPLESS_MAIN(ConfigTests)

#include "config_tests.moc"
