#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>

class QTcpServer;
class QTcpSocket;

class ChatServer final : public QObject
{
    Q_OBJECT
public:
    explicit ChatServer(QObject *parent = nullptr);

public slots:
    void start(quint16 port);
    void stop();

signals:
    void listeningChanged(bool listening);
    void logAdded(const QString &message);
    void onlineChanged(int count);

private:
    void acceptClients();
    void readClient(QTcpSocket *socket);
    void handleMessage(QTcpSocket *socket, const QJsonObject &message);
    void removeClient(QTcpSocket *socket);
    void broadcast(const QJsonObject &message);
    void publishUsers();
    void reject(QTcpSocket *socket, const QString &reason);

    QTcpServer *listener_ = nullptr;
    QHash<QTcpSocket *, QString> clients_;
};
