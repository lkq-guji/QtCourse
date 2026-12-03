#include "simulator.h"
#include "domain/topology.h"

#include <QJsonDocument>
#include <QTcpSocket>
#include <algorithm>
#include <utility>

using namespace classpilot::protocol;

namespace classpilot::simulation {
namespace {

QJsonObject initialAttributes(DeviceType type)
{
    switch (type) {
    case DeviceType::Projector: return {{"power", false}, {"status", "off"}};
    case DeviceType::Light: return {{"power", false}, {"brightness", 0}};
    case DeviceType::AirConditioner: return {{"power", false}, {"mode", "cool"},
                                            {"target_temperature", 25}, {"current_temperature", 28.0}};
    case DeviceType::Curtain: return {{"position", 100}, {"motion", "stopped"}};
    case DeviceType::EnvironmentSensor: return {{"temperature", 28.0}, {"humidity", 62.0}, {"illuminance", 550.0}};
    }
    return {};
}

bool apply(Device &device, const Command &command)
{
    auto &a = device.attributes;
    if (command.action == "set_power" &&
        (device.type == DeviceType::Projector || device.type == DeviceType::Light ||
         device.type == DeviceType::AirConditioner)) {
        const bool on = command.parameters.value("power").toBool();
        a.insert("power", on);
        if (device.type == DeviceType::Projector)
            a.insert("status", on ? "on" : "off");
        return true;
    }
    const auto set = [&](const char *verb, const char *parameter, const char *attribute) {
        if (command.action != verb)
            return false;
        a.insert(attribute, command.parameters.value(parameter));
        return true;
    };
    switch (device.type) {
    case DeviceType::Light: return set("set_brightness", "brightness", "brightness");
    case DeviceType::AirConditioner:
        return set("set_temperature", "temperature", "target_temperature") ||
               set("set_mode", "mode", "mode");
    case DeviceType::Curtain: return set("set_position", "position", "position");
    default: return false;
    }
}

} // namespace

struct Simulator::Node {
    Device device;
    QTcpSocket socket;
    JsonLineFramer framer;
    qint64 sequence = 0;
    qint64 inboundSequence = -1;
    qint64 retryAt = 0;
    int backoffMs = 500;
    qint64 handshakeDeadline = 0;
    qint64 heartbeatAt = 0;
    qint64 telemetryAt = 0;
    bool registered = false;
    bool held = false;
    bool paused = false;
    bool dropAck = false;
};

Simulator::Simulator(QObject *parent) : QObject(parent)
{
    timer.setInterval(100);
    connect(&timer, &QTimer::timeout, this, &Simulator::tick);
    clock.start();

    for (auto device : demoDevices()) {
        auto node = std::make_unique<Node>();
        node->device = std::move(device);
        node->device.attributes = initialAttributes(node->device.type);
        auto *peer = node.get();
        connect(&peer->socket, &QTcpSocket::connected, this, [this, peer] {
            peer->handshakeDeadline = clock.elapsed() + 4000;
            QStringList capabilities = peer->device.attributes.keys();
            send(*peer, Registration{peer->device.type, peer->device.name, capabilities});
        });
        connect(&peer->socket, &QTcpSocket::disconnected, this, [this, peer] {
            peer->registered = false;
            peer->retryAt = clock.elapsed() + peer->backoffMs;
            peer->backoffMs = std::min(peer->backoffMs * 2, 8000);
            emit notice(peer->device.id + QStringLiteral(" 已断开"));
        });
        connect(&peer->socket, &QTcpSocket::errorOccurred, this, [this, peer](auto error) {
            if (error != QAbstractSocket::RemoteHostClosedError) {
                peer->retryAt = clock.elapsed() + peer->backoffMs;
                peer->backoffMs = std::min(peer->backoffMs * 2, 8000);
                emit notice(peer->device.id + ": " + peer->socket.errorString());
            }
        });
        connect(&peer->socket, &QTcpSocket::readyRead, this, [this, peer] {
            const auto batch = peer->framer.push(peer->socket.readAll());
            for (const auto &frame : batch.frames) {
                emit traffic("in", peer->device.id, frame);
                const auto decoded = decode(frame);
                if (const auto value = std::get_if<Message>(&decoded))
                    receive(*peer, *value);
                else
                    emit notice(std::get<ProtocolError>(decoded).detail);
            }
            if (batch.error)
                peer->socket.abort();
        });
        nodes.push_back(std::move(node));
    }
}

Simulator::~Simulator()
{
    stop();
}

bool Simulator::start(const QHostAddress &address, quint16 targetPort, int heartbeat, int telemetry)
{
    if (!address.isLoopback() || targetPort == 0 || heartbeat < 100 || telemetry < 100)
        return false;
    stop();
    host = address;
    port = targetPort;
    heartbeatMs = heartbeat;
    telemetryMs = telemetry;
    running = true;
    for (auto &node : nodes) {
        node->held = node->paused = node->dropAck = false;
        node->retryAt = 0;
        node->backoffMs = 500;
    }
    timer.start();
    tick();
    return true;
}

void Simulator::stop()
{
    running = false;
    timer.stop();
    for (auto &node : nodes) {
        node->registered = false;
        node->socket.abort();
    }
}

QVector<SimulatedDevice> Simulator::snapshot() const
{
    QVector<SimulatedDevice> result;
    for (const auto &node : nodes) {
        QString state = QStringLiteral("未连接");
        if (node->held)
            state = QStringLiteral("故障断开");
        else if (node->registered)
            state = node->paused ? QStringLiteral("心跳暂停") : QStringLiteral("已注册");
        else if (running)
            state = QStringLiteral("连接／重试中");
        result.append({node->device, state});
    }
    return result;
}

void Simulator::write(Node &node, const QByteArray &wire)
{
    if (node.socket.state() == QAbstractSocket::ConnectedState) {
        if (node.socket.bytesToWrite() > 256 * 1024 || node.socket.write(wire) != wire.size()) {
            emit notice(node.device.id + QStringLiteral(" 发送缓冲超限或写入失败"));
            node.socket.abort();
            return;
        }
        emit traffic("out", node.device.id, wire.trimmed());
    }
}

void Simulator::send(Node &node, const Payload &payload)
{
    const auto wire = encode({node.device.id, node.device.classroomId, QDateTime::currentDateTimeUtc(),
                              ++node.sequence, payload});
    if (const auto bytes = std::get_if<QByteArray>(&wire))
        write(node, *bytes);
    else
        emit notice(std::get<ProtocolError>(wire).detail);
}

void Simulator::receive(Node &node, const Message &message)
{
    if (message.deviceId != node.device.id || message.classroomId != node.device.classroomId ||
        message.sequence <= node.inboundSequence)
        return;
    node.inboundSequence = message.sequence;
    if (const auto reply = std::get_if<RegistrationAck>(&message.payload)) {
        if (!reply->success) {
            emit notice(node.device.id + ": " + reply->message);
            node.socket.disconnectFromHost();
            return;
        }
        node.registered = true;
        node.backoffMs = 500;
        node.heartbeatAt = node.telemetryAt = clock.elapsed();
        send(node, Status{node.device.attributes});
        return;
    }

    if (const auto command = std::get_if<Command>(&message.payload); command && node.registered) {
        const bool applied = apply(node.device, *command);
        if (std::exchange(node.dropAck, false))
            return;
        send(node, CommandResult{command->id, applied, applied ? QString{} : QString("unsupported_command"),
                                 applied ? QStringLiteral("已执行") : QStringLiteral("设备不支持该命令"),
                                 applied ? node.device.attributes : QJsonObject{}});
        if (applied)
            send(node, DeviceEvent{"state_changed", QStringLiteral("模拟设备已执行命令")});
    }
}

Telemetry Simulator::environment(const Node &sensor) const
{
    double target = 28.0;
    double light = 80.0;
    for (const auto &node : nodes) {
        if (node->device.classroomId != sensor.device.classroomId)
            continue;
        const auto &a = node->device.attributes;
        if (node->device.type == DeviceType::AirConditioner && a.value("power").toBool())
            target = a.value("target_temperature").toDouble();
        if (node->device.type == DeviceType::Light && a.value("power").toBool())
            light += a.value("brightness").toDouble() * 6.0;
        if (node->device.type == DeviceType::Curtain)
            light += a.value("position").toDouble() * 4.7;
    }
    const auto previous = sensor.device.attributes.value("temperature").toDouble();
    const double temperature = previous + (target - previous) * 0.18;
    return {temperature, 62.0 - (28.0 - temperature) * 1.5, light};
}

void Simulator::tick()
{
    const auto now = clock.elapsed();
    for (auto &node : nodes) {
        if (!running || node->held)
            continue;
        if (node->socket.state() == QAbstractSocket::UnconnectedState && now >= node->retryAt) {
            node->framer.reset();
            node->sequence = 0;
            node->inboundSequence = -1;
            node->socket.setReadBufferSize(MaxFrameBytes + 2);
            node->socket.connectToHost(host, port);
        }
        if (node->socket.state() != QAbstractSocket::ConnectedState)
            continue;
        if (!node->registered && now >= node->handshakeDeadline) {
            node->socket.abort();
            continue;
        }
        if (!node->registered || node->paused)
            continue;
        if (now >= node->heartbeatAt) {
            node->heartbeatAt = now + heartbeatMs;
            send(*node, Heartbeat{});
        }
        if (node->device.type == DeviceType::EnvironmentSensor && now >= node->telemetryAt) {
            node->telemetryAt = now + telemetryMs;
            const auto values = environment(*node);
            node->device.attributes = {{"temperature", values.temperature}, {"humidity", values.humidity},
                                       {"illuminance", values.illuminance}};
            send(*node, values);
        }
    }
}

bool Simulator::inject(const QString &deviceId, Fault fault)
{
    const auto match = std::find_if(nodes.begin(), nodes.end(),
                                    [&](const auto &node) { return node->device.id == deviceId; });
    if (match == nodes.end() || !running)
        return false;

    auto &node = **match;
    switch (fault) {
    case Fault::Disconnect:
        node.held = true;
        node.socket.abort();
        return true;
    case Fault::PauseHeartbeat:
        node.paused = true;
        return true;
    case Fault::DropNextAck:
        node.dropAck = true;
        return true;
    case Fault::Restore:
        node.held = node.paused = node.dropAck = false;
        node.retryAt = 0;
        return true;
    case Fault::Malformed:
        if (!node.registered) return false;
        write(node, "{not-json}\n");
        return true;
    case Fault::OutOfRange: {
        if (!node.registered || node.device.type != DeviceType::EnvironmentSensor) return false;
        auto valid = encode({node.device.id, node.device.classroomId, QDateTime::currentDateTimeUtc(),
                              ++node.sequence, Telemetry{25, 60, 400}});
        auto object = QJsonDocument::fromJson(std::get<QByteArray>(valid)).object();
        object.insert("payload", QJsonObject{{"temperature", 99}, {"humidity", 60}, {"illuminance", 400}});
        write(node, QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n');
        return true;
    }
    }
    return false;
}

} // namespace classpilot::simulation
