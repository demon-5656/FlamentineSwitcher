#include "flamentine_switcher/services/rfid_reader_service.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <utility>

namespace FlamentineSwitcher::Services {

RfidReaderService::RfidReaderService(QObject* parent, QString helperPath, QString interpreter)
    : QObject(parent), helperPath_(std::move(helperPath)), interpreter_(std::move(interpreter)) {
    timeout_.setSingleShot(true);
    timeout_.setInterval(2500);
    connect(&timeout_, &QTimer::timeout, this, [this] {
        fail(QStringLiteral("Проверка RFID превысила 2,5 секунды"));
    });
    for (QProcess* process : {&check_, &reader_}) {
        connect(process, &QProcess::readyReadStandardError, this, [this, process] {
            stderr_ = (stderr_ + QString::fromUtf8(process->readAllStandardError())).right(4096);
        });
        connect(process, &QProcess::readyReadStandardOutput, this, [process] {
            process->readAllStandardOutput(); // Never log card data.
        });
        connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
            if (!stopping_ && error == QProcess::FailedToStart) {
                fail(QStringLiteral("Не удалось запустить RFID: %1").arg(process->errorString()));
            }
        });
    }
    connect(&check_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (stopping_ || state_ != State::Checking) return;
        timeout_.stop();
        stderr_ = (stderr_ + QString::fromUtf8(check_.readAllStandardError())).right(4096);
        if (status != QProcess::NormalExit || code != 0) {
            fail(QStringLiteral("Проверка RFID не пройдена: %1").arg(stderr_.trimmed()));
            return;
        }
        stderr_.clear();
        setState(State::Starting, QStringLiteral("RFID: запуск считывателя…"));
        reader_.start(interpreter_, {resolveHelper()});
        timeout_.start();
    });
    connect(&reader_, &QProcess::started, this, [this] {
        if (stopping_) return;
        timeout_.stop();
        setState(State::Running, QStringLiteral("RFID: процесс считывателя запущен"));
    });
    connect(&reader_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        if (stopping_ || state_ == State::Failed) return;
        stderr_ = (stderr_ + QString::fromUtf8(reader_.readAllStandardError())).right(4096);
        fail(QStringLiteral("Считыватель RFID остановился (код %1): %2").arg(code).arg(stderr_.trimmed()));
    });
    connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, [this] { setEnabled(false); });
}

RfidReaderService::~RfidReaderService() {
    stopChildren();
}

QString RfidReaderService::resolveHelper() const {
    if (!helperPath_.isEmpty()) return helperPath_;
    // Relative to the executable also supports relocated install prefixes.
    const QString relative = QDir(QCoreApplication::applicationDirPath())
        .filePath(QStringLiteral(FLAMENTINE_RFID_RELATIVE_HELPER));
    if (QFileInfo::exists(relative)) return relative;
    const QString installed = QStringLiteral(FLAMENTINE_RFID_INSTALLED_HELPER);
    if (QFileInfo::exists(installed)) return installed;
    return QStringLiteral(FLAMENTINE_RFID_SOURCE_HELPER);
}

void RfidReaderService::setEnabled(bool enabled) {
    if (!enabled) {
        stopChildren();
        setState(State::Disabled, QStringLiteral("RFID: выключен"));
        return;
    }
    if (state_ == State::Checking || state_ == State::Starting || state_ == State::Running) return;
    stderr_.clear();
    if (!QFileInfo::exists(resolveHelper())) {
        fail(QStringLiteral("Не найден помощник RFID: %1").arg(resolveHelper()));
        return;
    }
    setState(State::Checking, QStringLiteral("RFID: проверка подключения…"));
    check_.start(interpreter_, {resolveHelper(), QStringLiteral("--check")});
    timeout_.start();
}

void RfidReaderService::stopChildren() {
    stopping_ = true;
    timeout_.stop();
    for (QProcess* process : {&check_, &reader_}) {
        if (process->state() == QProcess::NotRunning) continue;
        process->terminate();
        if (!process->waitForFinished(500)) {
            process->kill();
            process->waitForFinished(200);
        }
    }
    stopping_ = false;
}

void RfidReaderService::fail(const QString& error) {
    stopChildren();
    setState(State::Failed, QStringLiteral("RFID: ошибка — %1").arg(error));
    emit failed(error);
}

void RfidReaderService::setState(State state, const QString& message) {
    state_ = state;
    emit statusChanged(message);
}

}  // namespace FlamentineSwitcher::Services
