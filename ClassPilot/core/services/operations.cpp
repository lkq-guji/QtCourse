#include "operations.h"

#include <QUuid>
#include <algorithm>

namespace classpilot {

Operations::Operations(DeviceServer &deviceServer, ControlService &control, SceneRunner &sceneRunner,
                       storage::Repository &repository)
    : server(deviceServer), runner(sceneRunner), repo(repository)
{
    connect(&server, &DeviceServer::fault, this, &Operations::raise);
    connect(&control, &ControlService::finished, this,
            [this](const QString &, const QString &deviceId, CommandState result, const QString &detail) {
        if (result == CommandState::TimedOut)
            raise(deviceId, "command_timeout", detail);
    });
    connect(&runner, &SceneRunner::finished, this, [this](const QVector<SceneOutcome> &outcomes) {
        if (activeSchedule.isEmpty())
            return;
        const auto succeeded = std::count_if(outcomes.cbegin(), outcomes.cend(),
            [](const auto &item) { return item.status == CommandState::Succeeded; });
        const auto available = outcomes.size();
        const QString status = succeeded == available ? "succeeded" : succeeded > 0 ? "partial" : "failed";
        repo.completeSchedule(activeSchedule, status, QString("成功 %1 / %2 台").arg(succeeded).arg(available));
        activeSchedule.clear();
        emit schedulesChanged();
    });
    connect(&clock, &QTimer::timeout, this, &Operations::dispatchDue);
    clock.start(500);
}

void Operations::raise(const QString &deviceId, const QString &kind, const QString &message)
{
    const auto devices = server.devices();
    const auto device = std::find_if(devices.cbegin(), devices.cend(),
                                     [&](const auto &item) { return item.id == deviceId; });
    if (device == devices.cend())
        return;
    const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto level = kind == "telemetry_range" ? AlarmLevel::Error : AlarmLevel::Warning;
    if (repo.raiseAlarm({id, device->id, device->classroomId, level, kind, message,
                         QDateTime::currentDateTimeUtc(), {}, {}}))
        emit alarmsChanged();
}

void Operations::dispatchDue()
{
    if (runner.busy() || !activeSchedule.isEmpty())
        return;
    const auto tasks = repo.schedules();
    if (!tasks)
        return;
    const auto now = QDateTime::currentDateTimeUtc();
    for (const auto &task : *tasks) {
        if (!task.enabled || task.lastExecutedAt.isValid() || task.executeAt > now)
            continue;
        if (!repo.claimSchedule(task.id, now))
            continue;

        const auto presets = repo.scenes().value_or(QVector<Scene>{});
        const auto preset = std::find_if(presets.cbegin(), presets.cend(), [&](const auto &item) {
            return item.id == task.sceneId;
        });
        activeSchedule = task.id;
        if (preset == presets.cend() || !runner.start(task.classroomId, *preset)) {
            repo.completeSchedule(task.id, "failed", "未能启动场景");
            activeSchedule.clear();
        }
        emit schedulesChanged();
        return;
    }
}

} // namespace classpilot
