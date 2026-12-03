#include "apps/monitor/monitor_window.h"
#include "apps/simulator/simulator.h"

#include <QLabel>
#include <QDateTimeEdit>
#include <QPlainTextEdit>
#include <QDir>
#include <QFileInfo>
#include <QComboBox>
#include <QPushButton>
#include <QTableWidget>
#include <QLineEdit>
#include <QListWidget>
#include <QTableView>
#include <QTemporaryDir>
#include <QtTest>

using namespace classpilot;

static bool capture(QWidget &window, const QString &name)
{
    const QString directory = qEnvironmentVariable("CLASSPILOT_SHOTS");
    if (directory.isEmpty())
        return true;
    QCoreApplication::processEvents();
    return QDir().mkpath(directory) && window.grab().save(QDir(directory).filePath(name + ".png"));
}

class MonitorViewTest : public QObject {
    Q_OBJECT
private slots:
    void deviceControlAndSceneOutcomes()
    {
        QTemporaryDir temp;
        storage::Database db;
        QVERIFY(db.open(temp.filePath("control.sqlite")));
        storage::Repository repo(db);
        DeviceServer server(repo);
        QVERIFY(server.start(QHostAddress::LocalHost, 0));
        ControlService control(server, repo, 900);
        SceneRunner scenes(server, control);
        Operations operations(server, control, scenes, repo);
        MonitorWindow window(server, repo, control, scenes, operations);
        window.show();
        simulation::Simulator simulator;
        QVERIFY(simulator.start(QHostAddress::LocalHost, server.port(), 250, 250));
        const auto online = [&] {
            const auto devices = server.devices();
            return std::count_if(devices.cbegin(), devices.cend(), [](const auto &entry) {
                return entry.state == DeviceState::Online;
            });
        };
        QTRY_COMPARE(online(), 15);
        auto *nav = window.findChild<QListWidget *>("navigation");
        auto *search = window.findChild<QLineEdit *>("deviceSearch");
        auto *table = window.findChild<QTableView *>("deviceTable");
        auto *button = window.findChild<QPushButton *>("sendCommand");
        auto *feedback = window.findChild<QLabel *>("commandFeedback");
        QVERIFY(nav && search && table && button && feedback);
        nav->setCurrentRow(2);
        search->setText("A101-PROJ-01");
        QVERIFY(table->model()->rowCount() == 1);
        table->selectRow(0);
        QTRY_VERIFY(button->isEnabled());
        button->click();
        QVERIFY(feedback->text().contains("等待"));
        QTRY_VERIFY(feedback->text().contains("成功"));
        QVERIFY(capture(window, "FIG-02-device-control"));
        QVERIFY(table->model()->index(0, 5).data().toString().contains("开启"));

        const QString curtain = "A101-CURTAIN-01";
        const QString light = "A101-LIGHT-01";
        QVERIFY(simulator.inject(curtain, simulation::Simulator::Fault::DropNextAck));
        QVERIFY(simulator.inject(light, simulation::Simulator::Fault::Disconnect));
        QTRY_COMPARE(online(), 14);
        auto *scenePreset = window.findChild<QComboBox *>("scenePreset");
        auto *execute = window.findChild<QPushButton *>("runScene");
        auto *result = window.findChild<QLabel *>("sceneResult");
        auto *outcomes = window.findChild<QTableWidget *>("sceneOutcomes");
        QVERIFY(scenePreset && execute && result && outcomes);
        nav->setCurrentRow(4);
        scenePreset->setCurrentIndex(scenePreset->findData("class_start"));
        execute->click();
        QTRY_VERIFY(result->text().contains("部分成功"));
        QCOMPARE(outcomes->rowCount(), 4);
        QVERIFY(result->text().contains("超时 1"));
        QVERIFY(result->text().contains("失败 1"));
        QVERIFY(capture(window, "FIG-03-scene-result"));

        const auto configs = repo.scenes();
        QVERIFY(configs);
        const auto found = std::find_if(configs->cbegin(), configs->cend(), [](const Scene &s) {
            return s.id == "class_start";
        });
        QVERIFY(found != configs->cend());
        for (auto *action : window.findChildren<QPushButton *>()) {
            if (action->text() != "重试选中设备")
                continue;
            for (int row = 0; row < outcomes->rowCount(); ++row)
                if (outcomes->item(row, 0)->text() == curtain)
                    outcomes->selectRow(row);
            QVERIFY(action->isEnabled());
            action->click();
        }
        QTRY_VERIFY(result->text().contains("全部成功"));
        QCOMPARE(outcomes->rowCount(), 1);
        QCOMPARE(outcomes->item(0, 0)->text(), curtain);
        const auto now = QDateTime::currentDateTimeUtc();
        const auto saved = repo.commands({now.addSecs(-20), now.addSecs(1), "A101", curtain, 20});
        QVERIFY(saved);
        QCOMPARE(saved->size(), 2);
        QCOMPARE(saved->front().status, CommandState::Succeeded);
        QCOMPARE(saved->back().status, CommandState::TimedOut);
        QVERIFY(saved->front().command.id != saved->back().command.id);
    }

    void scheduledPersistenceAndEvidencePages()
    {
        QTemporaryDir temp;
        const auto path = temp.filePath("operations.sqlite");
        int finalCommands = 0;
        {
            storage::Database db;
            QVERIFY(db.open(path));
            storage::Repository repo(db);
            DeviceServer server(repo);
            QVERIFY(server.start(QHostAddress::LocalHost, 0, 1200));
            ControlService control(server, repo, 900);
            SceneRunner scenes(server, control);
            Operations operations(server, control, scenes, repo);
            MonitorWindow window(server, repo, control, scenes, operations);
            window.show();
            simulation::Simulator simulator;
            QVERIFY(simulator.start(QHostAddress::LocalHost, server.port(), 250, 250));

            auto *nav = window.findChild<QListWidget *>("navigation");
            QVERIFY(nav);
            const auto openPage = [&](const QString &title) {
                const auto rows = nav->findItems(title, Qt::MatchExactly);
                if (rows.size() == 1) nav->setCurrentItem(rows.front());
            };
            const auto now = QDateTime::currentDateTimeUtc();
            const storage::HistoryFilter range{now.addSecs(-2), now.addSecs(35), {}, {}, 100};
            const auto online = [&] {
                const auto devices = server.devices();
                return std::count_if(devices.cbegin(), devices.cend(), [](const auto &entry) {
                    return entry.state == DeviceState::Online;
                });
            };
            QTRY_COMPARE(online(), 15);
            QTRY_VERIFY(repo.telemetry(range)->size() >= 6);
            QVERIFY(capture(window, "FIG-01-overview"));

            openPage("定时任务");
            auto *name = window.findChild<QLineEdit *>("scheduleName");
            auto *when = window.findChild<QDateTimeEdit *>("scheduleTime");
            auto *preset = window.findChild<QComboBox *>("schedulePreset");
            auto *save = window.findChild<QPushButton *>("addSchedule");
            auto *scheduleTable = window.findChild<QTableWidget *>("scheduleTable");
            QVERIFY(name && when && preset && save && scheduleTable);
            name->setText("A101 多媒体课");
            preset->setCurrentIndex(preset->findData("multimedia"));
            when->setDateTime(QDateTime::currentDateTime().addSecs(2));
            save->click();
            QCOMPARE(scheduleTable->rowCount(), 1);
            QTRY_COMPARE_WITH_TIMEOUT(scheduleTable->item(0, 4)->text(), QString("已完成"), 7000);
            const auto completed = repo.commands(range);
            QVERIFY(completed);
            finalCommands = completed->size();
            QCOMPARE(finalCommands, 6);
            QTest::qWait(650);
            QCOMPARE(repo.commands(range)->size(), finalCommands);

            openPage("历史曲线");
            auto *history = window.findChild<QPushButton *>("queryHistory");
            auto *historyStatus = window.findChild<QLabel *>("historyStatus");
            QVERIFY(history && historyStatus);
            history->click();
            QVERIFY(!historyStatus->text().startsWith("0 "));
            QVERIFY(capture(window, "FIG-04-history"));

            const QString sensor = "A101-ENV-01";
            QVERIFY(simulator.inject(sensor, simulation::Simulator::Fault::OutOfRange));
            QVERIFY(simulator.inject(sensor, simulation::Simulator::Fault::OutOfRange));
            QTRY_COMPARE(repo.openAlarmCount(), 1);
            QVERIFY(simulator.inject("A102-PROJ-01", simulation::Simulator::Fault::PauseHeartbeat));
            QTRY_COMPARE_WITH_TIMEOUT(online(), 14, 2500);
            QTRY_COMPARE(repo.openAlarmCount(), 2);
            QTest::qWait(650);
            QCOMPARE(repo.openAlarmCount(), 2);
            QVERIFY(simulator.inject("A102-PROJ-01", simulation::Simulator::Fault::Restore));
            QTRY_COMPARE(online(), 15);

            openPage("告警中心");
            auto *alarms = window.findChild<QTableWidget *>("alarmTable");
            auto *remark = window.findChild<QLineEdit *>("alarmRemark");
            auto *ack = window.findChild<QPushButton *>("ackAlarm");
            QVERIFY(alarms && remark && ack);
            QCOMPARE(alarms->rowCount(), 2);
            alarms->selectRow(0);
            QVERIFY(ack->isEnabled());
            remark->setText("确认模拟心跳暂停");
            ack->click();
            QCOMPARE(repo.openAlarmCount(), 1);
            QVERIFY(capture(window, "FIG-05-alarms"));

            openPage("通信日志");
            auto *type = window.findChild<QComboBox *>("logType");
            auto *query = window.findChild<QPushButton *>("queryLogs");
            auto *table = window.findChild<QTableWidget *>("trafficTable");
            auto *raw = window.findChild<QPlainTextEdit *>("rawMessage");
            QVERIFY(type && query && table && raw);
            type->setCurrentIndex(type->findData("ack"));
            query->click();
            QCOMPARE(table->rowCount(), 6);
            table->selectRow(0);
            QVERIFY(raw->toPlainText().contains("command_id"));
        }
        {
            storage::Database db;
            QVERIFY(db.open(path));
            storage::Repository repo(db);
            DeviceServer server(repo);
            QVERIFY(server.start(QHostAddress::LocalHost, 0));
            ControlService control(server, repo);
            SceneRunner scenes(server, control);
            Operations operations(server, control, scenes, repo);
            const auto tasks = repo.schedules();
            QVERIFY(tasks && tasks->size() == 1);
            QCOMPARE(tasks->front().executionStatus, QString("succeeded"));
            QVERIFY(!repo.claimSchedule(tasks->front().id, QDateTime::currentDateTimeUtc()));
            QTest::qWait(650);
            const auto now = QDateTime::currentDateTimeUtc();
            QCOMPARE(repo.commands({now.addSecs(-30), now, {}, {}, 100})->size(), finalCommands);
            QVERIFY(!repo.telemetry({now.addSecs(-30), now, {}, {}, 100})->isEmpty());
        }
    }

    void liveModelAndFilters()
    {
        QTemporaryDir temp;
        storage::Database db;
        QVERIFY(db.open(temp.filePath("view.sqlite")));
        storage::Repository repo(db);
        DeviceServer server(repo);
        QVERIFY(server.start(QHostAddress::LocalHost, 0));
        ControlService control(server, repo);
        SceneRunner scenes(server, control);
        Operations operations(server, control, scenes, repo);
        MonitorWindow window(server, repo, control, scenes, operations);
        window.show();
        auto *nav = window.findChild<QListWidget *>("navigation");
        auto *search = window.findChild<QLineEdit *>("deviceSearch");
        auto *table = window.findChild<QTableView *>("deviceTable");
        auto *environment = window.findChild<QLabel *>("environment");
        QVERIFY(nav && search && table && environment);
        QCOMPARE(table->model()->rowCount(), 15);
        nav->setCurrentRow(2);
        search->setText("A101-ENV");
        QCOMPARE(table->model()->rowCount(), 1);
        QCOMPARE(table->model()->index(0, 3).data().toString(), QString("离线"));
        simulation::Simulator simulator;
        QVERIFY(simulator.start(QHostAddress::LocalHost, server.port(), 250, 250));
        QTRY_COMPARE(table->model()->index(0, 3).data().toString(), QString("在线"));
        QTRY_VERIFY(environment->text().contains("lx"));
        table->selectRow(0);
        const auto previous = table->model();
        QVERIFY(simulator.inject("A101-ENV-01", simulation::Simulator::Fault::Disconnect));
        QTRY_COMPARE(table->model()->index(0, 3).data().toString(), QString("离线"));
        QCOMPARE(table->model(), previous);
        search->clear();
        QCOMPARE(table->model()->rowCount(), 15);
        window.resize(910, 590);
        QVERIFY(window.isVisible());
    }
};

QTEST_MAIN(MonitorViewTest)
#include "monitor_view_test.moc"
