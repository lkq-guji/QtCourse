#include "repository.h"
#include "domain/device_type.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSqlError>

namespace classpilot::storage {
namespace {

QString utc(const QDateTime &value)
{
    return value.isValid() ? value.toUTC().toString(Qt::ISODateWithMs) : QString{};
}

QDateTime timeAt(const QSqlQuery &query, int column)
{
    return QDateTime::fromString(query.value(column).toString(), Qt::ISODateWithMs);
}

QString json(const QJsonObject &object)
{
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

QJsonObject objectAt(const QSqlQuery &query, int column)
{
    return QJsonDocument::fromJson(query.value(column).toByteArray()).object();
}

QString commandStatus(CommandState state)
{
    switch (state) {
    case CommandState::Pending: return "pending";
    case CommandState::Succeeded: return "succeeded";
    case CommandState::Failed: return "failed";
    case CommandState::TimedOut: return "timed_out";
    }
    return {};
}

CommandState stateOf(const QString &value)
{
    if (value == "succeeded") return CommandState::Succeeded;
    if (value == "failed") return CommandState::Failed;
    if (value == "timed_out") return CommandState::TimedOut;
    return CommandState::Pending;
}

QString alarmLevel(AlarmLevel level)
{
    switch (level) {
    case AlarmLevel::Info: return "info";
    case AlarmLevel::Warning: return "warning";
    case AlarmLevel::Error: return "error";
    }
    return {};
}

AlarmLevel levelOf(const QString &value)
{
    if (value == "info") return AlarmLevel::Info;
    if (value == "error") return AlarmLevel::Error;
    return AlarmLevel::Warning;
}

} // namespace

bool Repository::write(const QString &sql, const QVariantList &binds, const QString &operation)
{
    const auto query = db.execute(sql, binds, operation);
    if (!query)
        return false;
    if (query->numRowsAffected() != 1)
        return db.fail(operation, "没有匹配的记录，或记录已被处理");
    return true;
}

std::optional<QSqlQuery> Repository::history(QString select, const QString &timeColumn,
                                             const HistoryFilter &filter, const QString &operation,
                                             const QString &conditions, const QVariantList &options)
{
    if (!filter.from.isValid() || !filter.to.isValid() || filter.from > filter.to ||
        filter.limit < 1 || filter.limit > 1000) {
        db.fail(operation, "需要有效的时间范围与 1 到 1000 条的查询上限");
        return std::nullopt;
    }
    // The identifiers come from fixed repository queries. Input values use bindings.
    QVariantList binds{utc(filter.from), utc(filter.to)};
    select += " WHERE " + timeColumn + " BETWEEN ? AND ?";
    if (!filter.classroomId.isEmpty()) {
        select += " AND classroom_id = ?";
        binds << filter.classroomId;
    }
    if (!filter.deviceId.isEmpty()) {
        select += " AND device_id = ?";
        binds << filter.deviceId;
    }
    select += conditions + " ORDER BY " + timeColumn + " DESC, id DESC LIMIT ?";
    binds << options << filter.limit;
    return db.execute(select, binds, operation);
}

template <typename Mapper>
auto Repository::readRows(std::optional<QSqlQuery> query, const QString &operation, Mapper map)
    -> std::optional<QVector<decltype(map(std::declval<const QSqlQuery &>()))>>
{
    if (!query)
        return std::nullopt;

    QVector<decltype(map(std::declval<const QSqlQuery &>()))> result;
    while (query->next())
        result.append(map(*query));
    if (query->lastError().isValid()) {
        db.fail(operation, query->lastError().text());
        return std::nullopt;
    }
    return result;
}

std::optional<QVector<Classroom>> Repository::classrooms()
{
    const QString operation = "查询教室";
    return readRows(db.execute("SELECT id,name,location,created_at FROM classrooms ORDER BY id", {}, operation),
                    operation, [](const QSqlQuery &q) {
        return Classroom{q.value(0).toString(), q.value(1).toString(), q.value(2).toString(), timeAt(q, 3)};
    });
}

std::optional<QVector<Device>> Repository::devices(const QString &classroomId)
{
    const QString operation = "查询设备";
    QString sql = "SELECT id,classroom_id,name,type,last_seen,last_state_json FROM devices";
    QVariantList binds;
    if (!classroomId.isEmpty()) {
        sql += " WHERE classroom_id=?";
        binds << classroomId;
    }
    return readRows(db.execute(sql + " ORDER BY id", binds, operation), operation, [](const QSqlQuery &q) {
        return Device{q.value(0).toString(), q.value(1).toString(), q.value(2).toString(),
                      deviceTypeFromName(q.value(3).toString()).value_or(DeviceType::EnvironmentSensor),
                      DeviceState::Offline, timeAt(q, 4), objectAt(q, 5)};
    });
}

bool Repository::updateDeviceState(const QString &deviceId, const QDateTime &seen, const QJsonObject &attributes)
{
    if (!seen.isValid())
        return db.fail("更新设备状态", "最后活跃时间无效");
    const auto time = utc(seen);
    return write("UPDATE devices SET last_seen=?,last_state_json=? WHERE id=? AND (last_seen IS NULL OR last_seen<=?)",
                 {time, json(attributes), deviceId, time}, "更新设备状态");
}

std::optional<QVector<Scene>> Repository::scenes()
{
    const QString operation = "查询场景";
    return readRows(db.execute("SELECT id,name,description,actions_json FROM scenes ORDER BY id", {}, operation),
                    operation, [](const QSqlQuery &q) {
        Scene scene{q.value(0).toString(), q.value(1).toString(), q.value(2).toString(), {}};
        const auto actions = QJsonDocument::fromJson(q.value(3).toByteArray()).array();
        for (const auto &item : actions) {
            const auto action = item.toObject();
            scene.actions.append(SceneAction{
                deviceTypeFromName(action.value("device_type").toString()).value_or(DeviceType::EnvironmentSensor),
                action.value("command").toString(), action.value("params").toObject()
            });
        }
        return scene;
    });
}

bool Repository::appendTelemetry(const TelemetryRecord &record)
{
    return write("INSERT INTO telemetry_records(device_id,classroom_id,timestamp,temperature,humidity,illuminance,payload_json)"
                 " VALUES (?,?,?,?,?,?,?)",
                 {record.deviceId, record.classroomId, utc(record.timestamp), record.values.temperature,
                  record.values.humidity, record.values.illuminance, json(record.payload)}, "保存遥测数据");
}

std::optional<QVector<TelemetryRecord>> Repository::telemetry(const HistoryFilter &filter)
{
    const QString operation = "查询遥测历史";
    return readRows(history("SELECT device_id,classroom_id,timestamp,temperature,humidity,illuminance,payload_json"
                            " FROM telemetry_records", "timestamp", filter, operation),
                    operation, [](const QSqlQuery &q) {
        return TelemetryRecord{q.value(0).toString(), q.value(1).toString(), timeAt(q, 2),
            {q.value(3).toDouble(), q.value(4).toDouble(), q.value(5).toDouble()}, objectAt(q, 6)};
    });
}

bool Repository::startCommand(const CommandRecord &record)
{
    return write("INSERT INTO command_records(command_id,device_id,classroom_id,command,params_json,status,created_at)"
                 " VALUES (?,?,?,?,?,'pending',?)",
                 {record.command.id, record.deviceId, record.classroomId, record.command.action,
                  json(record.command.parameters), utc(record.createdAt)}, "保存待处理命令");
}

bool Repository::finishCommand(const QString &commandId, CommandState status,
                               const QJsonObject &result, const QDateTime &finishedAt)
{
    if (status == CommandState::Pending || !finishedAt.isValid())
        return db.fail("保存命令结果", "需要最终状态与有效完成时间");
    const auto time = utc(finishedAt);
    return write("UPDATE command_records SET status=?,result_json=?,finished_at=?"
                 " WHERE command_id=? AND status='pending' AND created_at<=?",
                 {commandStatus(status), json(result), time, commandId, time}, "保存命令结果");
}

std::optional<QVector<CommandRecord>> Repository::commands(const HistoryFilter &filter)
{
    const QString operation = "查询命令历史";
    return readRows(history("SELECT device_id,classroom_id,command_id,command,params_json,created_at,status,result_json,finished_at"
                            " FROM command_records", "created_at", filter, operation),
                    operation, [](const QSqlQuery &q) {
        return CommandRecord{q.value(0).toString(), q.value(1).toString(),
            {q.value(2).toString(), q.value(3).toString(), objectAt(q, 4)},
            timeAt(q, 5), stateOf(q.value(6).toString()), objectAt(q, 7), timeAt(q, 8)};
    });
}

bool Repository::insertAlarm(const Alarm &alarm)
{
    return write("INSERT INTO alarms(id,device_id,classroom_id,level,type,message,status,created_at)"
                 " VALUES (?,?,?,?,?,?,'open',?)",
                 {alarm.id, alarm.deviceId, alarm.classroomId, alarmLevel(alarm.level), alarm.type,
                  alarm.message, utc(alarm.createdAt)}, "保存告警");
}

bool Repository::raiseAlarm(const Alarm &alarm)
{
    const auto query = db.execute(
        "INSERT INTO alarms(id,device_id,classroom_id,level,type,message,status,created_at)"
        " SELECT ?,?,?,?,?,?,'open',? WHERE NOT EXISTS("
        " SELECT 1 FROM alarms WHERE device_id=? AND type=? AND status='open')",
        {alarm.id, alarm.deviceId, alarm.classroomId, alarmLevel(alarm.level), alarm.type,
         alarm.message, utc(alarm.createdAt), alarm.deviceId, alarm.type}, "保存去重告警");
    return query && query->numRowsAffected() == 1;
}

int Repository::openAlarmCount()
{
    auto query = db.execute("SELECT count(*) FROM alarms WHERE status='open'", {}, "统计未处理告警");
    return query && query->next() ? query->value(0).toInt() : -1;
}

bool Repository::acknowledgeAlarm(const QString &id, const QDateTime &when, const QString &remark)
{
    if (!when.isValid())
        return db.fail("确认告警", "确认时间无效");
    const auto time = utc(when);
    return write("UPDATE alarms SET status='acknowledged',acknowledged_at=?,remark=COALESCE(?, '')"
                 " WHERE id=? AND status='open' AND created_at<=?",
                 {time, remark, id, time}, "确认告警");
}

std::optional<QVector<Alarm>> Repository::alarms(const HistoryFilter &filter)
{
    const QString operation = "查询告警";
    return readRows(history("SELECT id,device_id,classroom_id,level,type,message,created_at,acknowledged_at,remark"
                            " FROM alarms", "created_at", filter, operation),
                    operation, [](const QSqlQuery &q) {
        return Alarm{q.value(0).toString(), q.value(1).toString(), q.value(2).toString(), levelOf(q.value(3).toString()),
                     q.value(4).toString(), q.value(5).toString(), timeAt(q, 6), timeAt(q, 7), q.value(8).toString()};
    });
}

bool Repository::saveSchedule(const Schedule &schedule)
{
    return write("INSERT INTO schedules(id,name,classroom_id,scene_id,execute_at,enabled,last_executed_at,created_at)"
                 " VALUES (?,?,?,?,?,?,?,?) ON CONFLICT(id) DO UPDATE SET"
                 " name=excluded.name,classroom_id=excluded.classroom_id,scene_id=excluded.scene_id,"
                 " execute_at=excluded.execute_at,enabled=excluded.enabled,"
                 " last_executed_at=COALESCE(excluded.last_executed_at,schedules.last_executed_at)",
                 {schedule.id, schedule.name, schedule.classroomId, schedule.sceneId, utc(schedule.executeAt),
                  schedule.enabled, utc(schedule.lastExecutedAt), utc(QDateTime::currentDateTimeUtc())}, "保存定时任务");
}

bool Repository::claimSchedule(const QString &id, const QDateTime &when)
{
    const auto timestamp = utc(when);
    const auto query = db.execute("UPDATE schedules SET last_executed_at=?, enabled=0, execution_status='running'"
                                  " WHERE id=? AND enabled=1 AND last_executed_at IS NULL AND execute_at<=?",
                                  {timestamp, id, timestamp}, "认领一次性任务");
    return query && query->numRowsAffected() == 1;
}

bool Repository::completeSchedule(const QString &id, const QString &status, const QString &summary)
{
    return write("UPDATE schedules SET execution_status=?,execution_result=? WHERE id=? AND execution_status='running'",
                 {status, summary, id}, "记录定时任务结果");
}

bool Repository::setScheduleEnabled(const QString &id, bool enabled)
{
    return write("UPDATE schedules SET enabled=? WHERE id=? AND last_executed_at IS NULL",
                 {enabled, id}, "修改定时任务启用状态");
}

bool Repository::deleteSchedule(const QString &id)
{
    return write("DELETE FROM schedules WHERE id=? AND execution_status<>'running'", {id}, "删除定时任务");
}

std::optional<QVector<Schedule>> Repository::schedules()
{
    const QString operation = "查询定时任务";
    return readRows(db.execute("SELECT id,name,classroom_id,scene_id,execute_at,last_executed_at,enabled,execution_status,execution_result"
                               " FROM schedules ORDER BY execute_at,id", {}, operation),
                    operation, [](const QSqlQuery &q) {
        return Schedule{q.value(0).toString(), q.value(1).toString(), q.value(2).toString(), q.value(3).toString(),
                        timeAt(q, 4), timeAt(q, 5), q.value(6).toBool(), q.value(7).toString(), q.value(8).toString()};
    });
}

bool Repository::appendLog(const CommunicationLog &record)
{
    // Invalid or unregistered senders also need a log entry.
    return write("INSERT INTO communication_logs(device_id,classroom_id,direction,msg_type,summary,raw_message,result,timestamp)"
                 " VALUES (?,?,?,?,?,COALESCE(?, ''),?,?)",
                 {record.deviceId, record.classroomId, record.direction, record.messageType, record.summary,
                  record.rawMessage, record.result, utc(record.timestamp)}, "保存通信日志");
}

std::optional<QVector<CommunicationLog>> Repository::logs(const HistoryFilter &filter, const QString &messageType,
                                                           const QString &direction)
{
    const QString operation = "查询通信日志";
    QString conditions;
    QVariantList options;
    if (!messageType.isEmpty()) {
        conditions += " AND msg_type=?";
        options << messageType;
    }
    if (!direction.isEmpty()) {
        conditions += " AND direction=?";
        options << direction;
    }
    return readRows(history("SELECT device_id,classroom_id,direction,msg_type,summary,raw_message,result,timestamp"
                            " FROM communication_logs", "timestamp", filter, operation, conditions, options),
                    operation, [](const QSqlQuery &q) {
        return CommunicationLog{q.value(0).toString(), q.value(1).toString(), q.value(2).toString(), q.value(3).toString(),
                                q.value(4).toString(), q.value(5).toString(), q.value(6).toString(), timeAt(q, 7)};
    });
}

} // namespace classpilot::storage
