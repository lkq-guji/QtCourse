#include "logging.h"
#include "core/network/device_server.h"
#include <QCommandLineParser>

#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMainWindow>
#include <QMessageBox>
#include <QDir>
#include <QStackedWidget>
#include <QStatusBar>
#include <QVBoxLayout>
#include <algorithm>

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
    if (headless) {
        if (duration > 0) QTimer::singleShot(duration, &app, &QCoreApplication::quit);
        return app.exec();
    }
    QMainWindow window;
    window.setWindowTitle(QStringLiteral("ClassPilot · 智课中枢"));
    window.resize(860, 520);
    window.setMinimumSize(560, 360);

    auto *central = new QWidget(&window);
    auto *layout = new QHBoxLayout(central);
    layout->setContentsMargins(16, 16, 16, 12);
    layout->setSpacing(18);
    window.setCentralWidget(central);

    auto *navigation = new QListWidget(central);
    navigation->setAccessibleName(QStringLiteral("管理端导航"));
    navigation->setFixedWidth(156);
    layout->addWidget(navigation);

    auto *pages = new QStackedWidget(central);
    layout->addWidget(pages, 1);

    const QStringList pageNames{
        QStringLiteral("运行总览"),
        QStringLiteral("教室管理"),
        QStringLiteral("设备中心"),
        QStringLiteral("通信日志")
    };
    for (const QString &name : pageNames) {
        navigation->addItem(name);
        auto *page = new QWidget(pages);
        auto *pageLayout = new QVBoxLayout(page);
        auto *heading = new QLabel(name, page);
        QFont headingFont = heading->font();
        headingFont.setPointSize(18);
        headingFont.setBold(true);
        heading->setFont(headingFont);
        pageLayout->addWidget(heading);
        pageLayout->addStretch();
        pages->addWidget(page);
    }

    QObject::connect(navigation, &QListWidget::currentRowChanged,
                     pages, &QStackedWidget::setCurrentIndex);
    navigation->setCurrentRow(0);
    const auto updateStatus = [&] {
        const auto devices = server.devices();
        const auto count = std::count_if(devices.cbegin(), devices.cend(), [](const auto &d) {
            return d.state == classpilot::DeviceState::Online;
        });
        window.statusBar()->showMessage(QStringLiteral("监听 %1 · %2 / %3 台在线").arg(server.port()).arg(count).arg(devices.size()));
    };
    QObject::connect(&server, &classpilot::DeviceServer::deviceChanged, &window, updateStatus);
    updateStatus();
    window.statusBar()->addPermanentWidget(new QLabel(QStringLiteral("软件模拟")));

    window.show();
    qInfo("Management window opened");
    const int result = app.exec();
    qInfo("Management window closed (exit code %d)", result);
    return result;
}
