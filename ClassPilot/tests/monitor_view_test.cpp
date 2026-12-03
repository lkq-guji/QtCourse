#include "apps/monitor/monitor_window.h"
#include "apps/simulator/simulator.h"

#include <QLabel>
#include <QComboBox>
#include <QPushButton>
#include <QTableWidget>
#include <QLineEdit>
#include <QListWidget>
#include <QTableView>
#include <QTemporaryDir>
#include <QtTest>

using namespace classpilot;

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
        MonitorWindow window(server, repo, control, scenes);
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

        const auto configs = repo.scenes();
        QVERIFY(configs);
        const auto found = std::find_if(configs->cbegin(), configs->cend(), [](const Scene &s) {
            return s.id == "class_start";
        });
        QVERIFY(found != configs->cend());
        QVERIFY(scenes.start("A101", *found, curtain));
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
        MonitorWindow window(server, repo, control, scenes);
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
