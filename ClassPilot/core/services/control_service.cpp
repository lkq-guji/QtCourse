#include "control_service.h"
#include <QUuid>

namespace classpilot {

QString commandStateLabel(CommandState state)
{
    switch (state) {
    case CommandState::Pending: return "等待 ACK";
    case CommandState::Succeeded: return "成功";
    case CommandState::Failed: return "失败";
    case CommandState::TimedOut: return "超时";
    }
    return {};
}

ControlService::ControlService(DeviceServer &deviceServer, storage::Repository &repository, int deadlineMs)
    : server(deviceServer), repo(repository), timeoutMs(deadlineMs)
{
    clock.start();
    timer.setInterval(100);
    connect(&timer, &QTimer::timeout, this, [this] {
        const auto now = clock.elapsed();
        for (const auto &id : pending.keys()) {
            const auto deadline = pending.value(id).deadline;
            if (deadline > 0 && now >= deadline)
                resolve(id, CommandState::TimedOut, "未收到匹配的 ACK");
        }
    });
    timer.start();
    connect(&server, &DeviceServer::acknowledgement, this, [this](const protocol::Message &message) {
        const auto &ack = std::get<CommandResult>(message.payload);
        const auto entry = pending.constFind(ack.commandId);
        if (entry == pending.cend() || !entry->saved || entry->device.id != message.deviceId)
            return;
        if (clock.elapsed() >= entry->deadline)
            resolve(ack.commandId, CommandState::TimedOut, "ACK 迟于截止时间");
        else
            resolve(ack.commandId, ack.success ? CommandState::Succeeded : CommandState::Failed,
                    ack.message, ack.success ? ack.attributes : QJsonObject{});
    });
    connect(&server, &DeviceServer::deviceChanged, this, [this](const Device &device) {
        if (device.state != DeviceState::Offline)
            return;
        for (const auto &id : pending.keys())
            if (pending.value(id).device.id == device.id)
                resolve(id, CommandState::Failed, "设备离线");
    });
}

bool ControlService::busy(const QString &deviceId) const
{
    for (const auto &entry : pending)
        if (entry.device.id == deviceId)
            return true;
    return false;
}

QString ControlService::submit(const Device &device, const QString &action, const QJsonObject &parameters)
{
    if (device.id.isEmpty() || busy(device.id))
        return {};
    const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    pending.insert(id, Pending{device, Command{id, action, parameters}});
    QTimer::singleShot(0, this, [this, id] { send(id); });
    return id;
}

void ControlService::send(const QString &id)
{
    auto entry = pending.find(id);
    if (entry == pending.end())
        return;
    entry->saved = repo.startCommand({entry->device.id, entry->device.classroomId, entry->command,
                                      QDateTime::currentDateTimeUtc(), CommandState::Pending, {}, {}});
    if (!entry->saved) {
        resolve(id, CommandState::Failed, "命令记录写入失败");
        return;
    }
    entry->deadline = clock.elapsed() + timeoutMs;
    if (!server.sendCommand(entry->device.id, entry->command))
        resolve(id, CommandState::Failed, "设备离线或命令未发送");
}

void ControlService::resolve(const QString &id, CommandState status, const QString &detail,
                             const QJsonObject &attributes)
{
    const auto value = pending.take(id);
    if (value.device.id.isEmpty())
        return;
    if (value.saved && !repo.finishCommand(id, status, {{"message", detail}, {"attributes", attributes}},
                                          QDateTime::currentDateTimeUtc())) {
        emit finished(id, value.device.id, CommandState::Failed, "命令结果写入失败");
        return;
    }
    if (status == CommandState::Succeeded && !attributes.isEmpty())
        server.confirmAttributes(value.device.id, attributes);
    emit finished(id, value.device.id, status, detail);
}

SceneRunner::SceneRunner(DeviceServer &deviceServer, ControlService &service) : server(deviceServer), control(service)
{
    connect(&control, &ControlService::finished, this,
            [this](const QString &id, const QString &device, CommandState result, const QString &detail) {
        auto item = queues.find(device);
        if (item == queues.end() || item->pendingId != id)
            return;
        if (result == CommandState::Succeeded && item->next < item->actions.size()) {
            next(device);
            return;
        }
        outcomes.append({device, result, detail});
        queues.erase(item);
        if (queues.isEmpty())
            emit finished(outcomes);
    });
}

bool SceneRunner::start(const QString &room, const Scene &scene, const QString &only)
{
    if (busy())
        return false;
    outcomes.clear();
    for (const auto &device : server.devices()) {
        if (device.classroomId != room || (!only.isEmpty() && device.id != only))
            continue;
        QVector<SceneAction> actions;
        for (const auto &action : scene.actions)
            if (action.target == device.type)
                actions.append(action);
        if (!actions.isEmpty())
            queues.insert(device.id, {device, actions, 0, {}});
    }
    if (queues.isEmpty())
        return false;
    QTimer::singleShot(0, this, [this] {
        for (const auto &id : queues.keys())
            next(id);
    });
    return true;
}

void SceneRunner::next(const QString &deviceId)
{
    auto &queue = queues[deviceId];
    const auto &step = queue.actions.at(queue.next++);
    queue.pendingId = control.submit(queue.device, step.command, step.parameters);
    if (!queue.pendingId.isEmpty())
        return;
    outcomes.append({deviceId, CommandState::Failed, "设备已有待处理命令"});
    queues.remove(deviceId);
    if (queues.isEmpty())
        emit finished(outcomes);
}

} // namespace classpilot
