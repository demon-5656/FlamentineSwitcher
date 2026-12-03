#pragma once

#include <QObject>
#include <QProcess>
#include <QTimer>

namespace FlamentineSwitcher::Services {

// Owns only the opt-in helper child, never a system/user service.
class RfidReaderService : public QObject {
    Q_OBJECT
public:
    enum class State { Disabled, Checking, Starting, Running, Failed };
    Q_ENUM(State)

    explicit RfidReaderService(QObject* parent = nullptr,
                               QString helperPath = {},
                               QString interpreter = QStringLiteral("python3"));
    ~RfidReaderService() override;
    void setEnabled(bool enabled);
    State state() const { return state_; }
    qint64 processId() const { return reader_.processId(); }

signals:
    void statusChanged(const QString& message);
    void failed(const QString& error);

private:
    void fail(const QString& error);
    void stopChildren();
    void setState(State state, const QString& message);
    QString resolveHelper() const;

    QString helperPath_;
    QString interpreter_;
    QString stderr_;
    QProcess check_;
    QProcess reader_;
    QTimer timeout_;
    State state_ = State::Disabled;
    bool stopping_ = false;
};

}  // namespace FlamentineSwitcher::Services
