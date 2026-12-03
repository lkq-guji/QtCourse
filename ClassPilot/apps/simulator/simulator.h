#pragma once

#include "protocol/json_line_framer.h"

#include <QElapsedTimer>
#include <QHostAddress>
#include <QObject>
#include <QTimer>
#include <memory>
#include <vector>

namespace classpilot::simulation {

struct SimulatedDevice {
    Device device;
    QString connection;
};

class Simulator : public QObject {
    Q_OBJECT
public:
    enum class Fault { Disconnect, PauseHeartbeat, DropNextAck, Malformed, OutOfRange, Restore };
    explicit Simulator(QObject *parent = nullptr);
    ~Simulator() override;

    bool start(const QHostAddress &host, quint16 port, int heartbeatMs = 5000, int telemetryMs = 3000);
    void stop();
    QVector<SimulatedDevice> snapshot() const;
    bool inject(const QString &deviceId, Fault fault);

signals:
    void traffic(const QString &direction, const QString &deviceId, const QByteArray &bytes);
    void notice(const QString &text);

private:
    struct Node;
    void tick();
    void receive(Node &node, const protocol::Message &message);
    void send(Node &node, const protocol::Payload &payload);
    void write(Node &node, const QByteArray &wire);
    Telemetry environment(const Node &sensor) const;

    std::vector<std::unique_ptr<Node>> nodes;
    QTimer timer;
    QElapsedTimer clock;
    QHostAddress host;
    quint16 port = 9000;
    int heartbeatMs = 5000;
    int telemetryMs = 3000;
    bool running = false;
};

} // namespace classpilot::simulation
