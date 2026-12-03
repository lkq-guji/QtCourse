#pragma once

#include "core/network/device_server.h"

namespace classpilot {

class ControlService : public QObject {
    Q_OBJECT
public:
    ControlService(DeviceServer &server, storage::Repository &repository, int timeoutMs = 3000);
    QString submit(const Device &device, const QString &action, const QJsonObject &parameters);
    bool busy(const QString &deviceId) const;

signals:
    void finished(const QString &commandId, const QString &deviceId, CommandState result, const QString &detail);

private:
    struct Pending {
        Device device;
        Command command;
        qint64 deadline = 0;
        bool saved = false;
    };

    void send(const QString &id);
    void resolve(const QString &id, CommandState status, const QString &detail, const QJsonObject &attributes = {});

    DeviceServer &server;
    storage::Repository &repo;
    QHash<QString, Pending> pending;
    QElapsedTimer clock;
    QTimer timer;
    int timeoutMs;
};

struct SceneOutcome {
    QString deviceId;
    CommandState status;
    QString detail;
};

class SceneRunner : public QObject {
    Q_OBJECT
public:
    SceneRunner(DeviceServer &server, ControlService &control);
    bool start(const QString &classroomId, const Scene &scene, const QString &onlyDeviceId = {});
    bool busy() const { return !queues.isEmpty(); }

signals:
    void finished(const QVector<SceneOutcome> &outcomes);

private:
    struct Queue {
        Device device;
        QVector<SceneAction> actions;
        int next = 0;
        QString pendingId;
    };
    void next(const QString &deviceId);

    DeviceServer &server;
    ControlService &control;
    QHash<QString, Queue> queues;
    QVector<SceneOutcome> outcomes;
};

QString commandStateLabel(CommandState state);

} // namespace classpilot
