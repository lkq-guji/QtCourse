#include "apps/monitor/monitor_window.h"
#include "apps/simulator/simulator.h"

#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QTableView>
#include <QTemporaryDir>
#include <QtTest>

using namespace classpilot;

class MonitorViewTest : public QObject {
    Q_OBJECT
private slots:
    void liveModelAndFilters()
    {
        QTemporaryDir temp;
        storage::Database db;
        QVERIFY(db.open(temp.filePath("view.sqlite")));
        storage::Repository repo(db);
        DeviceServer server(repo);
        QVERIFY(server.start(QHostAddress::LocalHost, 0));
        MonitorWindow window(server, repo);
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
