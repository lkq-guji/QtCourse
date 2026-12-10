#include "chatserver.h"
#include "../common/protocol.h"
#include "../common/windowstyle.h"

#include <QCommandLineParser>
#include <QDateTime>
#include <QHBoxLayout>
#include <QHostAddress>
#include <QLabel>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QThread>
#include <QVBoxLayout>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    applyWindowStyle(app);
    QCommandLineParser parser;
    parser.addHelpOption();
    const QCommandLineOption portOption(QStringLiteral("port"), QStringLiteral("自动启动监听"),
                                        QStringLiteral("port"));
    parser.addOption(portOption);
    parser.process(app);
    bool validPort = false;
    const int startPort = parser.value(portOption).toInt(&validPort);
    if (parser.isSet(portOption) && (!validPort || startPort < 1 || startPort > 65535))
        return 2;

    QMainWindow window;
    window.setWindowTitle(QStringLiteral("实验四 · 聊天室服务器"));
    auto *panel = new QWidget;
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(18, 15, 18, 15);
    layout->setSpacing(10);
    window.setCentralWidget(panel);

    auto *heading = new QLabel(QStringLiteral("聊天室服务器"));
    heading->setObjectName(QStringLiteral("heading"));
    layout->addWidget(heading);

    auto *controls = new QHBoxLayout;
    auto *portLabel = new QLabel(QStringLiteral("TCP 端口"));
    auto *port = new QSpinBox;
    port->setRange(1, 65535);
    port->setValue(validPort ? startPort : Protocol::DefaultPort);
    port->setAccessibleName(portLabel->text());
    auto *start = new QPushButton(QStringLiteral("启动服务器"));
    start->setObjectName(QStringLiteral("primary"));
    auto *stop = new QPushButton(QStringLiteral("停止服务器"));
    stop->setEnabled(false);
    controls->addWidget(portLabel);
    controls->addWidget(port);
    controls->addWidget(start);
    controls->addWidget(stop);
    controls->addStretch();
    layout->addLayout(controls);

    auto *state = new QLabel(QStringLiteral("状态 · 未启动     在线 · 0 人"));
    state->setObjectName(QStringLiteral("connection"));
    layout->addWidget(state);
    auto *logLabel = new QLabel(QStringLiteral("服务器日志"));
    auto *log = new QPlainTextEdit;
    log->setReadOnly(true);
    log->setMaximumBlockCount(500);
    log->setAccessibleName(logLabel->text());
    layout->addWidget(logLabel);
    layout->addWidget(log, 1);

    QThread networkThread;
    auto *server = new ChatServer;
    server->moveToThread(&networkThread);
    QObject::connect(&networkThread, &QThread::finished, server, &QObject::deleteLater);
    auto startListening = [&] {
        start->setEnabled(false);
        port->setEnabled(false);
        QMetaObject::invokeMethod(server, "start", Qt::QueuedConnection,
                                  Q_ARG(quint16, quint16(port->value())));
    };
    QObject::connect(start, &QPushButton::clicked, &window, startListening);
    QObject::connect(stop, &QPushButton::clicked, server, &ChatServer::stop, Qt::QueuedConnection);

    bool listening = false;
    int online = 0;
    auto updateState = [&] {
        state->setText(QStringLiteral("状态 · %1     在线 · %2 人")
                       .arg(listening ? QStringLiteral("监听中") : QStringLiteral("已停止"))
                       .arg(online));
    };
    QObject::connect(server, &ChatServer::listeningChanged, &window, [&](bool running) {
        listening = running;
        start->setEnabled(!running);
        stop->setEnabled(running);
        port->setEnabled(!running);
        updateState();
    });
    QObject::connect(server, &ChatServer::onlineChanged, &window, [&](int count) {
        online = count;
        updateState();
    });
    QObject::connect(server, &ChatServer::logAdded, log, [log](const QString &line) {
        const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz"));
        log->appendPlainText(QStringLiteral("[%1] %2").arg(stamp, line));
    });

    networkThread.start();
    window.resize(665, 420);
    window.show();
    if (parser.isSet(portOption))
        startListening();
    const int result = app.exec();
    QMetaObject::invokeMethod(server, "stop", Qt::BlockingQueuedConnection);
    networkThread.quit();
    networkThread.wait();
    return result;
}
