#pragma once

#include "database.h"
#include "domain/models.h"

#include <utility>

namespace classpilot::storage {

struct HistoryFilter {
    QDateTime from;
    QDateTime to;
    QString classroomId;
    QString deviceId;
    int limit = 100;
};

struct TelemetryRecord {
    QString deviceId;
    QString classroomId;
    QDateTime timestamp;
    Telemetry values;
    QJsonObject payload;
};

struct CommandRecord {
    QString deviceId;
    QString classroomId;
    Command command;
    QDateTime createdAt;
    CommandState status = CommandState::Pending;
    QJsonObject result;
    QDateTime finishedAt;
};

struct CommunicationLog {
    QString deviceId;
    QString classroomId;
    QString direction;
    QString messageType;
    QString summary;
    QString rawMessage;
    QString result;
    QDateTime timestamp;
};

class Repository {
public:
    explicit Repository(Database &database) : db(database) {}

    std::optional<QVector<Classroom>> classrooms();
    std::optional<QVector<Device>> devices(const QString &classroomId = {});
    std::optional<QVector<Scene>> scenes();
    bool updateDeviceState(const QString &deviceId, const QDateTime &seen, const QJsonObject &attributes);

    bool appendTelemetry(const TelemetryRecord &record);
    std::optional<QVector<TelemetryRecord>> telemetry(const HistoryFilter &filter);

    bool startCommand(const CommandRecord &record);
    bool finishCommand(const QString &commandId, CommandState status,
                       const QJsonObject &result, const QDateTime &finishedAt);
    std::optional<QVector<CommandRecord>> commands(const HistoryFilter &filter);

    bool insertAlarm(const Alarm &alarm);
    bool raiseAlarm(const Alarm &alarm);
    int openAlarmCount();
    bool acknowledgeAlarm(const QString &id, const QDateTime &when, const QString &remark);
    std::optional<QVector<Alarm>> alarms(const HistoryFilter &filter);

    bool saveSchedule(const Schedule &schedule);
    bool claimSchedule(const QString &id, const QDateTime &when);
    bool completeSchedule(const QString &id, const QString &status, const QString &summary);
    bool setScheduleEnabled(const QString &id, bool enabled);
    bool deleteSchedule(const QString &id);
    std::optional<QVector<Schedule>> schedules();

    bool appendLog(const CommunicationLog &record);
    std::optional<QVector<CommunicationLog>> logs(const HistoryFilter &filter, const QString &messageType = {},
                                                  const QString &direction = {});

private:
    Database &db;
    bool write(const QString &sql, const QVariantList &binds, const QString &operation);
    std::optional<QSqlQuery> history(QString select, const QString &timeColumn,
                                     const HistoryFilter &filter, const QString &operation,
                                     const QString &conditions = {}, const QVariantList &options = {});

    template <typename Mapper>
    auto readRows(std::optional<QSqlQuery> query, const QString &operation, Mapper map)
        -> std::optional<QVector<decltype(map(std::declval<const QSqlQuery &>()))>>;
};

} // namespace classpilot::storage
