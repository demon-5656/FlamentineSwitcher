#include <QtTest>
#include <QTemporaryDir>
#include <QFile>
#include <cerrno>
#include <csignal>
#include "flamentine_switcher/services/rfid_reader_service.h"

using Service = FlamentineSwitcher::Services::RfidReaderService;

class RfidReaderTests : public QObject {
    Q_OBJECT
    QTemporaryDir directory_;
    QString helper(const QByteArray& body) {
        const auto path = directory_.filePath(QStringLiteral("helper.py"));
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly)) return {};
        file.write(body);
        return path;
    }
    bool gone(qint64 pid) { return ::kill(static_cast<pid_t>(pid), 0) == -1 && errno == ESRCH; }
private slots:
    void disabledDoesNotRunHelper() {
        const auto marker = directory_.filePath(QStringLiteral("accessed"));
        QFile::remove(marker);
        const auto path = helper("from pathlib import Path\nPath('" + marker.toUtf8() + "').touch()\n");
        Service service(nullptr, path);
        QSignalSpy errors(&service, &Service::failed);
        service.setEnabled(false);
        QTest::qWait(100);
        QVERIFY(!QFile::exists(marker));
        QCOMPARE(errors.count(), 0);
        QCOMPARE(service.state(), Service::State::Disabled);
    }
    void enablesOnceAndStops() {
        const auto marker = directory_.filePath(QStringLiteral("calls"));
        QFile::remove(marker);
        const auto path = helper("import sys,time\nwith open('" + marker.toUtf8() + "','a') as f: f.write('check\\n' if '--check' in sys.argv else 'run\\n')\nif '--check' not in sys.argv: time.sleep(60)\n");
        Service service(nullptr, path);
        service.setEnabled(true);
        service.setEnabled(true);
        QTRY_COMPARE(service.state(), Service::State::Running);
        const auto pid = service.processId();
        QVERIFY(pid > 0);
        QTest::qWait(100);
        service.setEnabled(true);
        QCOMPARE(service.processId(), pid);
        QFile calls(marker);
        QVERIFY(calls.open(QIODevice::ReadOnly));
        QCOMPARE(calls.readAll(), QByteArray("check\nrun\n"));
        service.setEnabled(false);
        QCOMPARE(service.state(), Service::State::Disabled);
        QVERIFY(gone(pid));
    }
    void preflightFailureReportsStderr() {
        Service service(nullptr, helper("import sys\nprint('test prerequisites missing',file=sys.stderr)\nsys.exit(2)\n"));
        QSignalSpy errors(&service, &Service::failed);
        service.setEnabled(true);
        QTRY_COMPARE(service.state(), Service::State::Failed);
        QCOMPARE(errors.count(), 1);
        QVERIFY(errors.at(0).at(0).toString().contains(QStringLiteral("test prerequisites missing")));
        QCOMPARE(service.processId(), 0);
    }
    void unexpectedExitIsNotEnabledSuccess() {
        Service service(nullptr, helper("import sys,time\nif '--check' not in sys.argv:\n time.sleep(.1)\n print('test device lost',file=sys.stderr)\n sys.exit(3)\n"));
        QSignalSpy errors(&service, &Service::failed);
        service.setEnabled(true);
        QTRY_COMPARE(service.state(), Service::State::Failed);
        QCOMPARE(errors.count(), 1);
        QVERIFY(errors.at(0).at(0).toString().contains(QStringLiteral("test device lost")));
    }
    void preflightIsBoundedAndChildReaped() {
        Service service(nullptr, helper("import time\ntime.sleep(60)\n"));
        QElapsedTimer elapsed;
        elapsed.start();
        service.setEnabled(true);
        QTRY_COMPARE_WITH_TIMEOUT(service.state(), Service::State::Failed, 3500);
        QVERIFY(elapsed.elapsed() < 3500);
    }
    void destructionStopsChild() {
        const auto path = helper("import sys,time\nif '--check' not in sys.argv: time.sleep(60)\n");
        qint64 pid = 0;
        {
            Service service(nullptr, path);
            service.setEnabled(true);
            QTRY_COMPARE(service.state(), Service::State::Running);
            pid = service.processId();
        }
        QVERIFY(pid > 0);
        QVERIFY(gone(pid));
    }
    void stopEscalatesWhenTermIsIgnored() {
        const auto marker = directory_.filePath(QStringLiteral("ignoring-term"));
        QFile::remove(marker);
        const auto path = helper("import sys,signal,time\nfrom pathlib import Path\nif '--check' not in sys.argv:\n signal.signal(signal.SIGTERM,signal.SIG_IGN)\n Path('" + marker.toUtf8() + "').touch()\n time.sleep(60)\n");
        Service service(nullptr, path);
        service.setEnabled(true);
        QTRY_COMPARE(service.state(), Service::State::Running);
        QTRY_VERIFY(QFile::exists(marker));
        const auto pid = service.processId();
        service.setEnabled(false);
        QVERIFY(pid > 0);
        QVERIFY(gone(pid));
        QCOMPARE(service.state(), Service::State::Disabled);
    }
    void disableDuringPreflight() {
        Service service(nullptr, helper("import time\ntime.sleep(60)\n"));
        QSignalSpy errors(&service, &Service::failed);
        service.setEnabled(true);
        QCOMPARE(service.state(), Service::State::Checking);
        service.setEnabled(false);
        QTest::qWait(100);
        QCOMPARE(service.state(), Service::State::Disabled);
        QCOMPARE(errors.count(), 0);
    }
    void missingInterpreterIsReported() {
        Service service(nullptr, helper("pass\n"), QStringLiteral("/nonexistent/flamentine-python"));
        QSignalSpy errors(&service, &Service::failed);
        service.setEnabled(true);
        QTRY_COMPARE(service.state(), Service::State::Failed);
        QCOMPARE(errors.count(), 1);
    }
};
QTEST_GUILESS_MAIN(RfidReaderTests)
#include "rfid_reader_tests.moc"
