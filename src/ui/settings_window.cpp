#include "flamentine_switcher/ui/settings_window.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace FlamentineSwitcher::Ui {

SettingsWindow::SettingsWindow(QWidget* parent)
    : QDialog(parent) {
    setWindowTitle(QStringLiteral("FlamentineSwitcher — Настройки"));
    setMinimumWidth(460);

    auto* rootLayout = new QVBoxLayout(this);
    auto* helpLabel = new QLabel(
        QStringLiteral("Для преобразования выделите текст и нажмите Meta+End.\n"
                       "Горячая клавиша регистрируется через KDE Plasma и может быть изменена в его настройках."));
    helpLabel->setWordWrap(true);
    rootLayout->addWidget(helpLabel);

    autostartCheckBox_ = new QCheckBox(QStringLiteral("Запускать вместе с Plasma"));
    notificationsCheckBox_ = new QCheckBox(QStringLiteral("Показывать уведомления"));
    switchLayoutAfterConversionCheckBox_ = new QCheckBox(QStringLiteral("Переключать раскладку после преобразования"));
    rootLayout->addWidget(autostartCheckBox_);
    rootLayout->addWidget(notificationsCheckBox_);
    rootLayout->addWidget(switchLayoutAfterConversionCheckBox_);
    rfidReaderCheckBox_ = new QCheckBox(QStringLiteral("Использовать считыватель RFID"));
    rfidReaderCheckBox_->setObjectName(QStringLiteral("rfidReaderEnabled"));
    rfidReaderCheckBox_->setToolTip(QStringLiteral("Номер карты вводится текстом в активное поле без Enter."));
    rootLayout->addWidget(rfidReaderCheckBox_);
    rfidStatusLabel_ = new QLabel(QStringLiteral("RFID: выключен"));
    rfidStatusLabel_->setWordWrap(true);
    rootLayout->addWidget(rfidStatusLabel_);

    saveStatusLabel_ = new QLabel;
    saveStatusLabel_->setWordWrap(true);
    saveStatusLabel_->setVisible(false);
    rootLayout->addWidget(saveStatusLabel_);
    rootLayout->addStretch();

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Apply | QDialogButtonBox::Close);
    rootLayout->addWidget(buttons);
    connect(buttons->button(QDialogButtonBox::Apply), &QPushButton::clicked, this, &SettingsWindow::apply);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::hide);
}

void SettingsWindow::loadFromConfig(const FlamentineSwitcher::Core::AppConfig& config) {
    currentConfig_ = config;
    notificationsCheckBox_->setChecked(config.notificationsEnabled);
    autostartCheckBox_->setChecked(config.autoStart);
    rfidReaderCheckBox_->setChecked(config.rfidReaderEnabled);
    switchLayoutAfterConversionCheckBox_->setChecked(config.conversion.switchLayoutAfterConversion);
    saveStatusLabel_->setVisible(false);
}

FlamentineSwitcher::Core::AppConfig SettingsWindow::buildConfig() const {
    auto config = currentConfig_;
    config.notificationsEnabled = notificationsCheckBox_->isChecked();
    config.autoStart = autostartCheckBox_->isChecked();
    config.rfidReaderEnabled = rfidReaderCheckBox_->isChecked();
    config.conversion.switchLayoutAfterConversion = switchLayoutAfterConversionCheckBox_->isChecked();
    return config;
}

void SettingsWindow::showSaveResult(const bool success, const QString& message) {
    saveStatusLabel_->setText(message);
    saveStatusLabel_->setStyleSheet(success ? QStringLiteral("color: #15803d;") : QStringLiteral("color: #b91c1c;"));
    saveStatusLabel_->setVisible(true);
}

void SettingsWindow::apply() {
    emit configApplied(buildConfig());
}

void SettingsWindow::showRfidStatus(const QString& message) {
    rfidStatusLabel_->setText(message);
}

}  // namespace FlamentineSwitcher::Ui