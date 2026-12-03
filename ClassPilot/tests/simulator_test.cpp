#include "apps/simulator/simulator.h"

#include <QProcess>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>

using namespace classpilot;
using namespace classpilot::protocol;
using namespace classpilot::simulation;

class MockServer : public QTcpServer {
public:
    QHash<QString, QTcpSocket *> online;
    QList<Message> received;
    int invalidJson = 0;
    int invalidField = 0;
    qint64 seq = 0;

    MockServer()
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (auto *socket = nextPendingConnection()) {
                connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
                    for (auto it = online.begin(); it != online.end();) {
                        if (it.value() == socket) it = online.erase(it);
                        else ++it;
                    }
                    socket->deleteLater();
                });
                connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
                    while (socket->canReadLine()) {
                        const auto parsed = decode(socket->readLine().trimmed());
                        if (const auto *error = std::get_if<ProtocolError>(&parsed)) {
                            invalidJson += error->code == ErrorCode::InvalidJson;
                            invalidField += error->code == ErrorCode::InvalidField;
                            continue;
                        }
                        const auto &message = std::get<Message>(parsed);
                        received.append(message);
                        if (std::holds_alternative<Registration>(message.payload)) {
                            online.insert(message.deviceId, socket);
                            send(message.deviceId, RegistrationAck{true, {}, "accepted"});
                        }
                    }
                });
            }
        });
    }

    void send(const QString &id, const Payload &value)
    {
        const auto data = encode({id, id.left(4), QDateTime::currentDateTimeUtc(), ++seq, value});
        const auto wire = std::get_if<QByteArray>(&data);
        if (online.contains(id) && wire)
            online.value(id)->write(*wire);
    }

    template<typename T> int count(const QString &id = {}) const
    {
        return std::count_if(received.cbegin(), received.cend(), [&](const Message &message) {
            return (id.isEmpty() || message.deviceId == id) && std::holds_alternative<T>(message.payload);
        });
    }
};

class SimulatorTest : public QObject {
    Q_OBJECT
private slots:
    void independentExecutable()
    {
        MockServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        QProcess child;
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("QT_FORCE_STDERR_LOGGING", "1");
        child.setProcessEnvironment(environment);
        child.start(QCoreApplication::applicationDirPath() + "/DeviceSimulator.exe",
                    {"--headless", "--port", QString::number(server.serverPort()),
                     "--heartbeat-ms", "150", "--telemetry-ms", "150", "--duration-ms", "1500"});
        QTRY_COMPARE_WITH_TIMEOUT(server.online.size(), 15, 3000);
        QTRY_VERIFY(server.count<Telemetry>() >= 3);
        QTRY_VERIFY(server.count<Heartbeat>() >= 15);
        server.send("A101-PROJ-01", Command{"cmd-probe", "set_power", {{"power", true}}});
        QTRY_COMPARE(server.count<CommandResult>("A101-PROJ-01"), 1);
        const auto match = std::find_if(server.received.cbegin(), server.received.cend(), [](const Message &message) {
            return std::holds_alternative<CommandResult>(message.payload);
        });
        QVERIFY(match != server.received.cend());
        const auto result = std::get<CommandResult>(match->payload);
        QCOMPARE(result.commandId, QString("cmd-probe"));
        QVERIFY(result.success);
        QVERIFY(result.attributes.value("power").toBool());
        QTRY_COMPARE_WITH_TIMEOUT(child.state(), QProcess::NotRunning, 4000);
        QCOMPARE(child.exitStatus(), QProcess::NormalExit);
        QCOMPARE(child.exitCode(), 0);
    }

    void faultsAndRecovery()
    {
        MockServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        Simulator simulator;
        QVERIFY(simulator.start(QHostAddress::LocalHost, server.serverPort(), 150, 150));
        QTRY_COMPARE(server.online.size(), 15);

        const QString sensor = "A101-ENV-01";
        const QString light = "A101-LIGHT-01";
        QVERIFY(simulator.inject(sensor, Simulator::Fault::Malformed));
        QVERIFY(simulator.inject(sensor, Simulator::Fault::OutOfRange));
        QTRY_COMPARE(server.invalidJson, 1);
        QTRY_COMPARE(server.invalidField, 1);

        QVERIFY(simulator.inject(sensor, Simulator::Fault::PauseHeartbeat));
        QTest::qWait(200);
        const auto beforePause = server.count<Heartbeat>(sensor);
        QTest::qWait(330);
        QCOMPARE(server.count<Heartbeat>(sensor), beforePause);
        QVERIFY(simulator.inject(sensor, Simulator::Fault::Restore));
        QTRY_VERIFY(server.count<Heartbeat>(sensor) > beforePause);

        QVERIFY(simulator.inject(light, Simulator::Fault::DropNextAck));
        server.send(light, Command{"drop", "set_power", {{"power", true}}});
        QTest::qWait(250);
        QCOMPARE(server.count<CommandResult>(light), 0);
        server.send(light, Command{"next", "set_brightness", {{"brightness", 90}}});
        QTRY_COMPARE(server.count<CommandResult>(light), 1);
        auto last = [&] {
            for (auto it = server.received.crbegin(); it != server.received.crend(); ++it)
                if (it->deviceId == sensor && std::holds_alternative<Telemetry>(it->payload))
                    return std::get<Telemetry>(it->payload).illuminance;
            return 0.0;
        };
        QTRY_VERIFY(last() > 900);

        QVERIFY(simulator.inject(light, Simulator::Fault::Disconnect));
        QTRY_VERIFY(!server.online.contains(light));
        QVERIFY(simulator.inject(light, Simulator::Fault::Restore));
        QTRY_VERIFY(server.online.contains(light));
        QCOMPARE(server.count<Registration>(light), 2);
    }
};

QTEST_GUILESS_MAIN(SimulatorTest)
#include "simulator_test.moc"
