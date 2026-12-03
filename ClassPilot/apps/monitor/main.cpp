#include "logging.h"
#include "monitor_window.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QMessageBox>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    initializeLogging("ClassPilot");
    QCommandLineParser parser;
    parser.setApplicationDescription("ClassPilot classroom monitor");
    parser.addHelpOption();
    parser.addOptions({{"port", "Loopback TCP port", "port", "9000"},
                       {"database", "SQLite file path", "path"},
                       {"headless", "Start the TCP service without a window"},
                       {"duration-ms", "Stop after a time in headless mode", "ms", "0"},
                       {"offline-ms", "Inactivity timeout", "ms", "15000"}});
    parser.process(app);

    bool portOk = false, durationOk = false, leaseOk = false;
    const auto port = parser.value("port").toUShort(&portOk);
    const auto duration = parser.value("duration-ms").toInt(&durationOk);
    const auto lease = parser.value("offline-ms").toInt(&leaseOk);
    const bool headless = parser.isSet("headless");
    if (!portOk || !durationOk || !leaseOk || duration < 0 || lease < 200) {
        qCritical("Invalid listener or timeout parameters");
        return 2;
    }

    classpilot::storage::Database database;
    if (!database.open(parser.isSet("database") ? parser.value("database") : database.defaultPath())) {
        if (!headless) QMessageBox::critical(nullptr, QStringLiteral("数据库初始化失败"),
            QStringLiteral("%1\n\n数据库位置：%2").arg(database.lastError(), QDir::toNativeSeparators(database.filePath())));
        return 1;
    }
    qInfo().noquote() << "SQLite database ready:" << QDir::toNativeSeparators(database.filePath());


    classpilot::storage::Repository repository(database);
    classpilot::DeviceServer server(repository);
    if (!server.start(QHostAddress::LocalHost, port, lease)) {
        qCritical().noquote() << "Listener failed:" << server.errorString();
        if (!headless)
            QMessageBox::critical(nullptr, QStringLiteral("服务启动失败"), server.errorString());
        return 1;
    }
    qInfo().noquote() << "Listening on 127.0.0.1:" << server.port();
    QObject::connect(&server, &classpilot::DeviceServer::traffic, &app, [](const auto &record) {
        qInfo().noquote() << record.direction << record.messageType << record.deviceId << record.result;
    });
    classpilot::ControlService control(server, repository);
    classpilot::SceneRunner scenes(server, control);
    classpilot::Operations operations(server, control, scenes, repository);
    if (headless) {
        if (duration > 0) QTimer::singleShot(duration, &app, &QCoreApplication::quit);
        return app.exec();
    }
    classpilot::MonitorWindow window(server, repository, control, scenes, operations);
    window.show();
    qInfo("Management window opened");
    const int result = app.exec();
    qInfo("Management window closed (exit code %d)", result);
    return result;
}
