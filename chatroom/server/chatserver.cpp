#include "chatserver.h"
#include "../common/protocol.h"

#include <QJsonArray>
#include <QStringList>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QThread>
#include <utility>

ChatServer::ChatServer(QObject *parent) : QObject(parent) {}

void ChatServer::start(quint16 port)
{
    Q_ASSERT(thread() == QThread::currentThread());
    if (!listener_) {
        listener_ = new QTcpServer(this);
        connect(listener_, &QTcpServer::newConnection, this, &ChatServer::acceptClients);
    }
    if (listener_->isListening())
        return;

    const bool listening = listener_->listen(QHostAddress::AnyIPv4, port);
    emit listeningChanged(listening);
    emit logAdded(listening ? tr("服务器已启动，正在监听 TCP %1").arg(port)
                            : tr("启动失败：%1").arg(listener_->errorString()));
}

void ChatServer::stop()
{
    if (!listener_ || !listener_->isListening())
        return;

    listener_->close();
    for (QTcpSocket *socket : clients_.keys()) {
        socket->disconnect(this);
        socket->abort();
        socket->deleteLater();
    }
    clients_.clear();
    emit onlineChanged(0);
    emit listeningChanged(false);
    emit logAdded(tr("服务器已停止，所有客户端连接已关闭"));
}

void ChatServer::acceptClients()
{
    while (QTcpSocket *socket = listener_->nextPendingConnection()) {
        if (clients_.size() >= 64) {
            socket->abort();
            socket->deleteLater();
            continue;
        }

        clients_.insert(socket, QString());
        socket->setReadBufferSize(Protocol::MaxFrameBytes + 1);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] { readClient(socket); });
        connect(socket, &QTcpSocket::disconnected, this, [this, socket] { removeClient(socket); });
        emit logAdded(tr("TCP 连接已接受：%1:%2").arg(socket->peerAddress().toString()).arg(socket->peerPort()));
        QTimer::singleShot(10000, socket, [this, socket] {
            if (clients_.contains(socket) && clients_.value(socket).isEmpty()) {
                reject(socket, tr("登录超时"));
                socket->disconnectFromHost();
            }
        });
        readClient(socket);
    }
}

void ChatServer::readClient(QTcpSocket *socket)
{
    while (clients_.contains(socket)) {
        QJsonObject message;
        switch (Protocol::read(socket, message)) {
        case Protocol::ReadResult::Incomplete:
            return;
        case Protocol::ReadResult::Invalid:
            emit logAdded(tr("收到无效 JSON 或超长数据，关闭连接"));
            reject(socket, tr("消息协议无效"));
            socket->disconnectFromHost();
            return;
        case Protocol::ReadResult::Complete:
            handleMessage(socket, message);
            break;
        }
    }
}

void ChatServer::handleMessage(QTcpSocket *socket, const QJsonObject &message)
{
    const QString type = message.value(QStringLiteral("type")).toString();
    const QString sender = clients_.value(socket);
    if (type == QStringLiteral("login") && sender.isEmpty()) {
        const QString name = message.value(QStringLiteral("name")).toString().trimmed();
        if (name.isEmpty() || name.size() > Protocol::MaxNicknameLength || name.contains(QChar::LineFeed)
            || name.contains(QChar::CarriageReturn) || clients_.values().contains(name)) {
            reject(socket, tr("昵称为空、太长、含换行或已被占用"));
            socket->disconnectFromHost();
            return;
        }
        if (!Protocol::send(socket, {{QStringLiteral("type"), QStringLiteral("login_ok")}}))
            return;
        clients_[socket] = name;
        emit logAdded(tr("JSON 登录成功：%1").arg(name));
        publishUsers();
        return;
    }

    if (sender.isEmpty() || type != QStringLiteral("message")) {
        reject(socket, tr("请登录后发送消息"));
        return;
    }

    const QString text = message.value(QStringLiteral("text")).toString().trimmed();
    const QString recipient = message.value(QStringLiteral("to")).toString();
    if (text.isEmpty() || text.size() > Protocol::MaxMessageLength) {
        reject(socket, tr("消息长度必须在 1 至 %1 个字符之间").arg(Protocol::MaxMessageLength));
        return;
    }

    const QJsonObject outgoing{{QStringLiteral("type"), QStringLiteral("message")},
                               {QStringLiteral("from"), sender},
                               {QStringLiteral("to"), recipient},
                               {QStringLiteral("text"), text}};
    if (recipient.isEmpty()) {
        emit logAdded(tr("广播 %1：%2").arg(sender, text));
        broadcast(outgoing);
        return;
    }

    QTcpSocket *peer = clients_.key(recipient, nullptr);
    if (!peer || peer == socket) {
        reject(socket, tr("私聊对象不可用"));
        return;
    }
    if (!Protocol::send(peer, outgoing)) {
        reject(socket, tr("私聊对象已断开"));
        return;
    }
    Protocol::send(socket, outgoing);
    emit logAdded(tr("私聊 %1 → %2").arg(sender, recipient));
}

void ChatServer::removeClient(QTcpSocket *socket)
{
    const QString name = clients_.take(socket);
    socket->deleteLater();
    if (!name.isEmpty()) {
        emit logAdded(tr("用户退出：%1").arg(name));
        publishUsers();
    }
}

void ChatServer::broadcast(const QJsonObject &message)
{
    const auto sockets = clients_.keys();
    for (QTcpSocket *socket : sockets) {
        if (!clients_.value(socket).isEmpty())
            Protocol::send(socket, message);
    }
}

void ChatServer::publishUsers()
{
    QStringList names;
    for (const QString &name : std::as_const(clients_)) {
        if (!name.isEmpty())
            names.append(name);
    }
    names.sort();
    emit onlineChanged(names.size());
    broadcast({{QStringLiteral("type"), QStringLiteral("users")},
               {QStringLiteral("users"), QJsonArray::fromStringList(names)}});
}

void ChatServer::reject(QTcpSocket *socket, const QString &reason)
{
    Protocol::send(socket, {{QStringLiteral("type"), QStringLiteral("error")},
                            {QStringLiteral("text"), reason}});
}
