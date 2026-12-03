#include "logging.h"
#include "simulator.h"

#include <QtWidgets>
#include <QCommandLineParser>

using classpilot::simulation::Simulator;

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    initializeLogging("DeviceSimulator");

    QCommandLineParser parser;
    parser.setApplicationDescription("ClassPilot loopback device simulator");
    parser.addHelpOption();
    parser.addOptions({{"host", "Loopback address", "address", "127.0.0.1"},
                       {"port", "TCP port", "port", "9000"},
                       {"headless", "Connect immediately and log to the console"},
                       {"heartbeat-ms", "Heartbeat interval (at least 100 ms)", "ms", "5000"},
                       {"telemetry-ms", "Telemetry interval (at least 100 ms)", "ms", "3000"},
                       {"duration-ms", "Exit after the specified interval in headless mode", "ms", "0"}});
    parser.process(app);
    bool heartbeatOk = false, telemetryOk = false, durationOk = false;
    const int heartbeat = parser.value("heartbeat-ms").toInt(&heartbeatOk);
    const int telemetry = parser.value("telemetry-ms").toInt(&telemetryOk);
    const int duration = parser.value("duration-ms").toInt(&durationOk);
    if (!heartbeatOk || !telemetryOk || !durationOk || heartbeat < 100 || telemetry < 100 || duration < 0) {
        qCritical("Invalid simulator intervals");
        return 2;
    }
    Simulator simulator;
    if (parser.isSet("headless")) {
        QObject::connect(&simulator, &Simulator::traffic, &app, [](const QString &direction, const QString &id, const QByteArray &bytes) {
            qInfo().noquote() << direction << id << QString::fromUtf8(bytes);
        });
        QObject::connect(&simulator, &Simulator::notice, &app, [](const QString &notice) { qInfo().noquote() << notice; });
        if (!simulator.start(QHostAddress(parser.value("host")), parser.value("port").toUShort(), heartbeat, telemetry))
            return 2;
        if (duration > 0)
            QTimer::singleShot(duration, &app, &QCoreApplication::quit);
        return app.exec();
    }

    QMainWindow window;
    window.setWindowTitle(QStringLiteral("DeviceSimulator · 设备模拟器"));
    window.resize(770, 660);
    window.setStyleSheet(R"(
QMainWindow { background: #f0f2f8; }
QLabel { color: #282d4a; }
QTableWidget, QPlainTextEdit { background: #ffffff; border: 1px solid #d2d8e9; alternate-background-color: #f6f7fc; }
QHeaderView::section { color: #29345d; background: #e5e7f5; padding: 6px; border: 0; }
QPushButton { color: #343367; background: #e7e7f8; border: 1px solid #ccd1e9; border-radius: 5px; padding: 6px 11px; }
QPushButton:hover { background: #d8d8f6; }
QPushButton:disabled { color: #6f7488; background: #e8eaf1; }
QPushButton#connectSimulator { color: white; background: #51479c; border-color: #51479c; }
QPushButton#connectSimulator:hover { background: #453b88; }
)");
    auto *central = new QWidget(&window);
    window.setCentralWidget(central);
    auto *layout = new QVBoxLayout(central);

    auto *connection = new QHBoxLayout;
    auto *address = new QLineEdit(parser.value("host"));
    auto *port = new QSpinBox;
    port->setRange(1, 65535);
    port->setValue(parser.value("port").toUShort());
    auto *start = new QPushButton(QStringLiteral("连接／重连"));
    start->setObjectName("connectSimulator");
    auto *stop = new QPushButton(QStringLiteral("断开"));
    connection->addWidget(new QLabel(QStringLiteral("管理端")));
    connection->addWidget(address, 1);
    connection->addWidget(port);
    connection->addWidget(start);
    connection->addWidget(stop);
    layout->addLayout(connection);

    auto *state = new QLabel(QStringLiteral("未连接"));
    layout->addWidget(state);
    auto *table = new QTableWidget(0, 4);
    table->setHorizontalHeaderLabels({QStringLiteral("设备 ID"), QStringLiteral("设备"),
                                     QStringLiteral("连接状态"), QStringLiteral("当前模拟状态")});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setStretchLastSection(true);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true);
    layout->addWidget(table, 3);

    auto *actions = new QHBoxLayout;
    auto *testMode = new QCheckBox(QStringLiteral("测试模式"));
    auto *fault = new QComboBox;
    fault->addItems({QStringLiteral("断开选中设备"), QStringLiteral("暂停心跳及遥测"), QStringLiteral("丢弃下一条 ACK"),
                    QStringLiteral("发送非法 JSON"), QStringLiteral("发送越界遥测"), QStringLiteral("恢复选中设备")});
    auto *inject = new QPushButton(QStringLiteral("应用故障"));
    inject->setEnabled(false);
    actions->addWidget(testMode);
    actions->addWidget(fault, 1);
    actions->addWidget(inject);
    layout->addLayout(actions);

    auto *log = new QPlainTextEdit;
    log->setReadOnly(true);
    log->setMaximumBlockCount(300);
    layout->addWidget(log, 2);
    QObject::connect(testMode, &QCheckBox::toggled, inject, &QPushButton::setEnabled);
    QObject::connect(inject, &QPushButton::clicked, &window, [&] {
        const auto *id = table->item(table->currentRow(), 0);
        if (!id || !simulator.inject(id->text(), static_cast<Simulator::Fault>(fault->currentIndex())))
            log->appendPlainText(QStringLiteral("请选择已启动的设备。越界遥测仅可用于环境传感器。"));
        else
            log->appendPlainText(id->text() + QStringLiteral(" · ") + fault->currentText());
    });
    QObject::connect(&simulator, &Simulator::traffic, &window, [&](const QString &direction, const QString &id, const QByteArray &bytes) {
        log->appendPlainText(QTime::currentTime().toString("HH:mm:ss") + " " + direction + " " + id +
                             " " + QString::fromUtf8(bytes.left(768)));
    });
    QObject::connect(&simulator, &Simulator::notice, log, &QPlainTextEdit::appendPlainText);
    QObject::connect(start, &QPushButton::clicked, &window, [&] {
        if (!simulator.start(QHostAddress(address->text()), quint16(port->value()), heartbeat, telemetry))
            log->appendPlainText(QStringLiteral("请输入本机回环地址，例如 127.0.0.1。"));
    });
    QObject::connect(stop, &QPushButton::clicked, &simulator, &Simulator::stop);

    const auto refresh = [&] {
        const auto rows = simulator.snapshot();
        int registered = 0;
        table->setRowCount(rows.size());
        for (int i = 0; i < rows.size(); ++i) {
            const auto &row = rows.at(i);
            const QStringList values{row.device.id, row.device.name, row.connection,
                QString::fromUtf8(QJsonDocument(row.device.attributes).toJson(QJsonDocument::Compact))};
            for (int column = 0; column < values.size(); ++column) {
                auto *item = table->item(i, column);
                if (!item)
                    table->setItem(i, column, new QTableWidgetItem(values.at(column)));
                else if (item->text() != values.at(column))
                    item->setText(values.at(column));
            }
            if (row.connection == QStringLiteral("已注册"))
                ++registered;
        }
        state->setText(QStringLiteral("软件模拟 · %1 / %2 台设备已注册").arg(registered).arg(rows.size()));
    };
    QTimer repaint;
    QObject::connect(&repaint, &QTimer::timeout, &window, refresh);
    repaint.start(350);
    refresh();
    window.show();
    return app.exec();
}
