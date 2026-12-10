#include "chatclient.h"
#include "../common/protocol.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>

ChatClient::ChatClient(QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle(tr("实验四 · 聊天室客户端"));
    resize(650, 432);
    auto *panel = new QWidget;
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(9);
    setCentralWidget(panel);

    auto *heading = new QLabel(tr("多用户聊天室"));
    heading->setObjectName(QStringLiteral("heading"));
    layout->addWidget(heading);
    auto *connection = new QHBoxLayout;
    auto *hostLabel = new QLabel(tr("服务器"));
    host_ = new QLineEdit(QStringLiteral("127.0.0.1"));
    host_->setAccessibleName(hostLabel->text());
    port_ = new QSpinBox;
    port_->setRange(1, 65535);
    port_->setValue(Protocol::DefaultPort);
    port_->setAccessibleName(tr("TCP 端口"));
    name_ = new QLineEdit;
    name_->setPlaceholderText(tr("昵称"));
    name_->setAccessibleName(tr("昵称"));
    name_->setMaxLength(Protocol::MaxNicknameLength);
    join_ = new QPushButton(tr("加入"));
    join_->setObjectName(QStringLiteral("primary"));
    leave_ = new QPushButton(tr("退出"));
    connection->addWidget(hostLabel);
    connection->addWidget(host_, 3);
    connection->addWidget(port_);
    connection->addWidget(name_, 2);
    connection->addWidget(join_);
    connection->addWidget(leave_);
    layout->addLayout(connection);
    status_ = new QLabel(tr("未连接"));
    status_->setObjectName(QStringLiteral("connection"));
    layout->addWidget(status_);

    auto *body = new QHBoxLayout;
    auto *history = new QVBoxLayout;
    history->addWidget(new QLabel(tr("消息记录")));
    messages_ = new QPlainTextEdit;
    messages_->setAccessibleName(tr("消息记录"));
    messages_->setReadOnly(true);
    messages_->setMaximumBlockCount(500);
    history->addWidget(messages_);
    auto *roster = new QVBoxLayout;
    roster->addWidget(new QLabel(tr("在线成员")));
    users_ = new QListWidget;
    users_->setAccessibleName(tr("在线成员"));
    roster->addWidget(users_);
    body->addLayout(history, 4);
    body->addLayout(roster, 1);
    layout->addLayout(body, 1);

    auto *composer = new QHBoxLayout;
    recipient_ = new QComboBox;
    recipient_->setAccessibleName(tr("收件人"));
    recipient_->setMinimumWidth(110);
    text_ = new QLineEdit;
    text_->setAccessibleName(tr("消息"));
    text_->setPlaceholderText(tr("输入消息，按 Enter 发送"));
    text_->setMaxLength(Protocol::MaxMessageLength);
    send_ = new QPushButton(tr("发送"));
    send_->setObjectName(QStringLiteral("primary"));
    composer->addWidget(recipient_);
    composer->addWidget(text_, 1);
    composer->addWidget(send_);
    layout->addLayout(composer);
    updateUsers(QJsonArray{});
    setSession(Session::Offline);
    name_->setFocus();

    socket_.setReadBufferSize(Protocol::MaxFrameBytes + 1);
    auto *loginTimer = new QTimer(this);
    loginTimer->setInterval(10000);
    loginTimer->setSingleShot(true);
    connect(loginTimer, &QTimer::timeout, this, [this] {
        if (session_ == Session::Connecting) {
            setSession(Session::Offline);
            setStatus(tr("连接或登录超时，请检查服务器地址及端口"));
            socket_.abort();
        }
    });

    connect(join_, &QPushButton::clicked, this, &ChatClient::join);
    connect(name_, &QLineEdit::returnPressed, this, &ChatClient::join);
    connect(leave_, &QPushButton::clicked, this, &ChatClient::leave);
    connect(send_, &QPushButton::clicked, this, &ChatClient::sendMessage);
    connect(text_, &QLineEdit::returnPressed, this, &ChatClient::sendMessage);
    connect(users_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        const int index = recipient_->findData(item->data(Qt::UserRole));
        if (index >= 0) {
            recipient_->setCurrentIndex(index);
            text_->setFocus();
        }
    });

    connect(&socket_, &QTcpSocket::stateChanged, this, [this, loginTimer](QAbstractSocket::SocketState state) {
        if (state == QAbstractSocket::HostLookupState || state == QAbstractSocket::ConnectingState)
            loginTimer->start();
        else if (state == QAbstractSocket::UnconnectedState)
            loginTimer->stop();
    });
    connect(&socket_, &QTcpSocket::connected, this, [this] {
        Protocol::send(&socket_, {{QStringLiteral("type"), QStringLiteral("login")},
                                   {QStringLiteral("name"), nickname_}});
    });
    connect(&socket_, &QTcpSocket::readyRead, this, &ChatClient::readMessages);
    connect(&socket_, &QTcpSocket::disconnected, this, [this] {
        if (session_ == Session::Leaving)
            setStatus(tr("已退出聊天室"));
        else if (session_ != Session::Offline)
            setStatus(tr("服务器已断开，可重新加入"));
        updateUsers(QJsonArray{});
        setSession(Session::Offline);
    });

#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    auto socketError = &QTcpSocket::errorOccurred;
#else
    auto socketError = QOverload<QAbstractSocket::SocketError>::of(&QTcpSocket::error);
#endif
    connect(&socket_, socketError, this, [this, loginTimer](QAbstractSocket::SocketError error) {
        if (error == QAbstractSocket::RemoteHostClosedError && session_ == Session::Online)
            return;
        if (session_ == Session::Connecting) {
            loginTimer->stop();
            setStatus(tr("连接失败：%1").arg(socket_.errorString()));
            setSession(Session::Offline);
        } else if (session_ == Session::Online) {
            setStatus(tr("连接中断：%1").arg(socket_.errorString()));
            updateUsers(QJsonArray{});
            setSession(Session::Offline);
            socket_.abort();
        }
    });
}

void ChatClient::join()
{
    if (session_ != Session::Offline || socket_.state() != QAbstractSocket::UnconnectedState)
        return;
    const QString host = host_->text().trimmed();
    nickname_ = name_->text().trimmed();
    if (host.isEmpty() || nickname_.isEmpty()) {
        setStatus(tr("请输入服务器地址和昵称"));
        return;
    }
    setSession(Session::Connecting);
    setStatus(tr("正在连接 %1:%2…").arg(host).arg(port_->value()));
    socket_.connectToHost(host, quint16(port_->value()));
}

void ChatClient::leave()
{
    if (session_ != Session::Online)
        return;
    setSession(Session::Leaving);
    setStatus(tr("正在退出…"));
    socket_.disconnectFromHost();
}

void ChatClient::readMessages()
{
    while (session_ == Session::Connecting || session_ == Session::Online) {
        QJsonObject message;
        switch (Protocol::read(&socket_, message)) {
        case Protocol::ReadResult::Incomplete:
            return;
        case Protocol::ReadResult::Invalid:
            setStatus(tr("收到无效数据，连接已关闭"));
            updateUsers(QJsonArray{});
            setSession(Session::Offline);
            socket_.abort();
            return;
        case Protocol::ReadResult::Complete:
            handleMessage(message);
            break;
        }
    }
}

void ChatClient::handleMessage(const QJsonObject &message)
{
    const QString type = message.value(QStringLiteral("type")).toString();
    if (type == QStringLiteral("error")) {
        setStatus(message.value(QStringLiteral("text")).toString());
        if (session_ == Session::Connecting) {
            setSession(Session::Offline);
            socket_.disconnectFromHost();
        }
        return;
    }
    if (type == QStringLiteral("login_ok") && session_ == Session::Connecting) {
        setSession(Session::Online);
        messages_->clear();
        setWindowTitle(tr("实验四 · 聊天室客户端 · %1").arg(nickname_));
        setStatus(tr("已连接 · %1").arg(nickname_));
        text_->setFocus();
        return;
    }
    if (session_ != Session::Online)
        return;
    if (type == QStringLiteral("users")) {
        updateUsers(message.value(QStringLiteral("users")).toArray());
    } else if (type == QStringLiteral("message")) {
        const QString from = message.value(QStringLiteral("from")).toString();
        const QString to = message.value(QStringLiteral("to")).toString();
        const QString text = message.value(QStringLiteral("text")).toString();
        const QString name = to.isEmpty() ? from : tr("私聊 %1 → %2").arg(from, to);
        messages_->appendPlainText(tr("%1：%2").arg(name, text));
        setStatus(tr("已连接 · %1").arg(nickname_));
    }
}

void ChatClient::updateUsers(const QJsonArray &users)
{
    const QString current = recipient_->currentData().toString();
    users_->clear();
    recipient_->clear();
    recipient_->addItem(tr("全体成员"), QString());
    for (const QJsonValue &value : users) {
        const QString name = value.toString();
        const bool self = name == nickname_;
        auto *item = new QListWidgetItem(self ? tr("%1（我）").arg(name) : name, users_);
        item->setData(Qt::UserRole, name);
        if (!self)
            recipient_->addItem(tr("私聊 %1").arg(name), name);
    }
    const int index = recipient_->findData(current);
    recipient_->setCurrentIndex(qMax(0, index));
}

void ChatClient::sendMessage()
{
    const QString content = text_->text().trimmed();
    if (session_ != Session::Online || content.isEmpty())
        return;
    if (Protocol::send(&socket_, {{QStringLiteral("type"), QStringLiteral("message")},
                                   {QStringLiteral("to"), recipient_->currentData().toString()},
                                   {QStringLiteral("text"), content}}))
        text_->clear();
}

void ChatClient::setSession(Session next)
{
    session_ = next;
    const bool offline = next == Session::Offline;
    const bool online = next == Session::Online;
    host_->setEnabled(offline);
    port_->setEnabled(offline);
    name_->setEnabled(offline);
    join_->setEnabled(offline);
    leave_->setEnabled(online);
    text_->setEnabled(online);
    recipient_->setEnabled(online);
    send_->setEnabled(online);
    if (offline)
        setWindowTitle(tr("实验四 · 聊天室客户端"));
}

void ChatClient::setStatus(const QString &text)
{
    status_->setText(text);
}
