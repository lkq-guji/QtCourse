#include "device_server.h"

#include <QJsonDocument>
#include <algorithm>

using namespace classpilot::protocol;

namespace classpilot {
namespace {

QString typeOf(const QByteArray &frame)
{
    return QJsonDocument::fromJson(frame).object().value("msg_type").toString();
}

} // namespace

DeviceServer::DeviceServer(storage::Repository &repository, QObject *parent)
    : QObject(parent), repo(repository)
{
    if (const auto devices = repo.devices())
        for (const auto &device : *devices)
            known.insert(device.id, device);

    clock.start();
    connect(&server, &QTcpServer::newConnection, this, &DeviceServer::acceptConnections);
    connect(&timer, &QTimer::timeout, this, &DeviceServer::tick);
}

DeviceServer::~DeviceServer()
{
    timer.stop();
    server.close();
    for (auto *socket : sessions.keys()) {
        QObject::disconnect(socket, nullptr, this, nullptr);
        socket->abort();
    }
}

bool DeviceServer::start(const QHostAddress &address, quint16 port, int timeout)
{
    if (!address.isLoopback() || timeout < 200 || server.isListening() || known.isEmpty())
        return false;
    if (!server.listen(address, port))
        return false;
    offlineMs = timeout;
    timer.start(std::clamp(timeout / 3, 100, 500));
    return true;
}

QVector<Device> DeviceServer::devices() const
{
    QVector<Device> rows = known.values();
    std::sort(rows.begin(), rows.end(), [](const Device &a, const Device &b) { return a.id < b.id; });
    return rows;
}

void DeviceServer::record(const QString &direction, const QString &type, const QString &id,
                          const QString &classroom, const QString &summary,
                          const QByteArray &frame, const QString &result)
{
    storage::CommunicationLog log{id, classroom, direction, type, summary,
        QString::fromUtf8(frame.left(MaxFrameBytes)), result, QDateTime::currentDateTimeUtc()};
    repo.appendLog(log);
    emit traffic(log);
}

void DeviceServer::acceptConnections()
{
    while (auto *socket = server.nextPendingConnection()) {
        if (sessions.size() >= 40 || !socket->peerAddress().isLoopback()) {
            socket->abort();
            socket->deleteLater();
            continue;
        }
        socket->setReadBufferSize(MaxFrameBytes + 2);
        auto &session = sessions[socket];
        session.createdAt = clock.elapsed();
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] { read(socket); });
        connect(socket, &QTcpSocket::disconnected, this, [this, socket] { disconnect(socket); });
    }
}

void DeviceServer::read(QTcpSocket *socket)
{
    auto it = sessions.find(socket);
    if (it == sessions.end())
        return;
    const auto batch = it->framer.push(socket->readAll());
    for (const auto &frame : batch.frames) {
        if (!sessions.contains(socket))
            return;
        const auto decoded = decode(frame);
        if (const auto message = std::get_if<Message>(&decoded)) {
            receive(socket, *message, frame);
            continue;
        }
        const auto error = std::get<ProtocolError>(decoded);
        const auto id = sessions.value(socket).deviceId;
        const auto type = typeOf(frame);
        record("in", type.isEmpty() ? QString("invalid") : type, id, known.value(id).classroomId,
               error.detail, frame, "rejected");
        if (!id.isEmpty() && type == "telemetry" && error.detail.startsWith("payload.") &&
            error.detail.contains("expected a number in")) {
            sessions[socket].telemetryFault = true;
            auto device = known.find(id);
            if (device != known.end() && device->state == DeviceState::Online) {
                device->state = DeviceState::Fault;
                emit deviceChanged(*device);
            }
            emit fault(id, "telemetry_range", error.detail);
        }
    }
    if (batch.error && sessions.contains(socket)) {
        const auto id = sessions.value(socket).deviceId;
        record("in", "oversized", id, known.value(id).classroomId, batch.error->detail, {}, "rejected");
        socket->abort();
    }
}

void DeviceServer::receive(QTcpSocket *socket, const Message &message, const QByteArray &frame)
{
    auto &session = sessions[socket];
    const auto type = typeOf(frame);
    if (const auto registration = std::get_if<Registration>(&message.payload)) {
        const auto device = known.find(message.deviceId);
        const bool valid = device != known.end() && device->classroomId == message.classroomId &&
                           device->type == registration->type;
        const bool active = std::any_of(sessions.cbegin(), sessions.cend(), [&](const Session &peer) {
            return peer.deviceId == message.deviceId;
        });
        if (!valid || active || !session.deviceId.isEmpty()) {
            const QString code = !valid ? "unknown_device" : "duplicate_registration";
            Device identity;
            identity.id = message.deviceId;
            identity.classroomId = message.classroomId;
            record("in", type, identity.id, identity.classroomId, code, frame, "rejected");
            send(socket, identity, RegistrationAck{false, code, QStringLiteral("注册被拒绝")});
            socket->disconnectFromHost();
            return;
        }
        session.deviceId = message.deviceId;
        session.inboundSeq = message.sequence;
        session.lastSeen = clock.elapsed();
        device->state = DeviceState::Online;
        device->lastSeen = QDateTime::currentDateTimeUtc();
        repo.updateDeviceState(device->id, device->lastSeen, device->attributes);
        record("in", type, device->id, device->classroomId, QStringLiteral("设备已注册"), frame);
        emit deviceChanged(*device);
        send(socket, *device, RegistrationAck{true, {}, QStringLiteral("已注册")});
        return;
    }

    auto device = known.find(session.deviceId);
    const bool acceptedType = std::holds_alternative<Heartbeat>(message.payload) ||
        std::holds_alternative<Status>(message.payload) || std::holds_alternative<Telemetry>(message.payload) ||
        std::holds_alternative<DeviceEvent>(message.payload) || std::holds_alternative<CommandResult>(message.payload);
    if (device == known.end() || message.deviceId != session.deviceId ||
        message.classroomId != device->classroomId || message.sequence <= session.inboundSeq ||
        !acceptedType || (std::holds_alternative<Telemetry>(message.payload) && device->type != DeviceType::EnvironmentSensor)) {
        record("in", type, message.deviceId, message.classroomId, QStringLiteral("会话、方向或序号无效"), frame, "rejected");
        return;
    }

    const bool reconnecting = device->state == DeviceState::Offline;
    session.inboundSeq = message.sequence;
    session.lastSeen = clock.elapsed();
    if (std::holds_alternative<Telemetry>(message.payload))
        session.telemetryFault = false;
    device->state = session.telemetryFault ? DeviceState::Fault : DeviceState::Online;
    device->lastSeen = QDateTime::currentDateTimeUtc();
    const auto status = std::get_if<Status>(&message.payload);
    const auto telemetry = std::get_if<Telemetry>(&message.payload);
    if (status)
        device->attributes = status->attributes;
    if (telemetry) {
        const auto payload = QJsonDocument::fromJson(frame).object().value("payload").toObject();
        device->attributes = payload;
        repo.appendTelemetry({device->id, device->classroomId, message.timestamp, *telemetry, payload});
    }
    if (reconnecting || status || telemetry)
        repo.updateDeviceState(device->id, device->lastSeen, device->attributes);
    QString summary = type;
    if (const auto event = std::get_if<DeviceEvent>(&message.payload))
        summary = event->message;
    record("in", type, device->id, device->classroomId, summary, frame);
    emit deviceChanged(*device);
    if (std::holds_alternative<CommandResult>(message.payload))
        emit acknowledgement(message);
}

bool DeviceServer::send(QTcpSocket *socket, const Device &device, const Payload &payload)
{
    const auto wire = encode({device.id, device.classroomId, QDateTime::currentDateTimeUtc(),
                              ++sessions[socket].outboundSeq, payload});
    const auto bytes = std::get_if<QByteArray>(&wire);
    if (!bytes || socket->bytesToWrite() > 256 * 1024 || socket->write(*bytes) != bytes->size())
        return false;
    const auto type = typeOf(*bytes);
    record("out", type, device.id, device.classroomId, type, bytes->trimmed());
    return true;
}

bool DeviceServer::sendCommand(const QString &id, const Command &command)
{
    const auto device = known.constFind(id);
    if (device == known.cend() || device->state != DeviceState::Online)
        return false;
    for (auto it = sessions.begin(); it != sessions.end(); ++it)
        if (it->deviceId == id)
            return send(it.key(), *device, command);
    return false;
}

void DeviceServer::confirmAttributes(const QString &id, const QJsonObject &attributes)
{
    auto device = known.find(id);
    if (device == known.end() || device->state != DeviceState::Online)
        return;
    for (auto it = attributes.constBegin(); it != attributes.constEnd(); ++it)
        device->attributes.insert(it.key(), it.value());
    repo.updateDeviceState(id, device->lastSeen, device->attributes);
    emit deviceChanged(*device);
}

void DeviceServer::setOffline(const QString &id)
{
    auto device = known.find(id);
    if (device == known.end() || device->state == DeviceState::Offline)
        return;
    device->state = DeviceState::Offline;
    emit deviceChanged(*device);
    emit fault(id, "offline", QStringLiteral("设备失去连接或未按时上报"));
}

void DeviceServer::disconnect(QTcpSocket *socket)
{
    const auto session = sessions.take(socket);
    if (!session.deviceId.isEmpty()) {
        record("local", "disconnect", session.deviceId, known.value(session.deviceId).classroomId,
               QStringLiteral("TCP 连接关闭"));
        setOffline(session.deviceId);
    }
    socket->deleteLater();
}

void DeviceServer::tick()
{
    const auto now = clock.elapsed();
    for (auto *socket : sessions.keys()) {
        const auto session = sessions.value(socket);
        if (session.deviceId.isEmpty()) {
            if (now - session.createdAt >= 5000)
                socket->abort();
        } else if (now - session.lastSeen >= offlineMs) {
            setOffline(session.deviceId);
        }
    }
}

} // namespace classpilot
