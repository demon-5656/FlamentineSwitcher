#include <QtTest>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QPushButton>
#include "flamentine_switcher/ui/settings_window.h"

class SettingsWindowTests : public QObject {
    Q_OBJECT
private slots:
    void rfidCheckboxAppliesAndReloads() {
        FlamentineSwitcher::Ui::SettingsWindow window;
        auto config = FlamentineSwitcher::Core::AppConfig::defaults();
        window.loadFromConfig(config);
        auto* checkbox = window.findChild<QCheckBox*>(QStringLiteral("rfidReaderEnabled"));
        QVERIFY(checkbox);
        QCOMPARE(checkbox->text(), QStringLiteral("Использовать считыватель RFID"));
        QVERIFY(!checkbox->isChecked());
        QSignalSpy applied(&window, &FlamentineSwitcher::Ui::SettingsWindow::configApplied);
        checkbox->setChecked(true);
        QVERIFY(window.buildConfig().rfidReaderEnabled);
        auto* buttons = window.findChild<QDialogButtonBox*>();
        QVERIFY(buttons);
        buttons->button(QDialogButtonBox::Apply)->click();
        QCOMPARE(applied.count(), 1);
        QVERIFY(qvariant_cast<FlamentineSwitcher::Core::AppConfig>(applied.at(0).at(0)).rfidReaderEnabled);
        config.rfidReaderEnabled = true;
        window.loadFromConfig(config);
        QVERIFY(checkbox->isChecked());
        checkbox->setChecked(false);
        QVERIFY(!window.buildConfig().rfidReaderEnabled);
    }
};
QTEST_MAIN(SettingsWindowTests)
#include "settings_window_tests.moc"
