#pragma once

#include "core/database/repository.h"
#include "protocol/json_line_framer.h"

#include <QElapsedTimer>
#include <QHash>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

namespace classpilot {

class DeviceServer : public QObject {
    Q_OBJECT
public:
    explicit DeviceServer(storage::Repository &repository, QObject *parent = nullptr);
    ~DeviceServer() override;

    bool start(const QHostAddress &address, quint16 port, int offlineMs = 15000);
    quint16 port() const { return server.serverPort(); }
    QString errorString() const { return server.errorString(); }
    QVector<Device> devices() const;
    bool sendCommand(const QString &deviceId, const Command &command);
    void confirmAttributes(const QString &deviceId, const QJsonObject &attributes);

signals:
    void deviceChanged(const Device &device);
    void traffic(const storage::CommunicationLog &record);
    void fault(const QString &deviceId, const QString &kind, const QString &detail);
    void acknowledgement(const protocol::Message &message);

private:
    struct Session {
        protocol::JsonLineFramer framer;
        QString deviceId;
        qint64 createdAt = 0;
        qint64 lastSeen = 0;
        qint64 inboundSeq = -1;
        qint64 outboundSeq = 0;
        bool telemetryFault = false;
    };

    void acceptConnections();
    void read(QTcpSocket *socket);
    void receive(QTcpSocket *socket, const protocol::Message &message, const QByteArray &frame);
    void disconnect(QTcpSocket *socket);
    void tick();
    bool send(QTcpSocket *socket, const Device &device, const protocol::Payload &payload);
    void setOffline(const QString &id);
    void record(const QString &direction, const QString &type, const QString &id,
                const QString &classroom, const QString &summary, const QByteArray &frame = {},
                const QString &result = QStringLiteral("ok"));

    storage::Repository &repo;
    QTcpServer server;
    QTimer timer;
    QElapsedTimer clock;
    QHash<QTcpSocket *, Session> sessions;
    QHash<QString, Device> known;
    int offlineMs = 15000;
};

} // namespace classpilot
