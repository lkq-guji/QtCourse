#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QString>
#include <QVector>

namespace classpilot {

enum class DeviceType { Projector, Light, AirConditioner, Curtain, EnvironmentSensor };
enum class DeviceState { Offline, Online, Fault };
enum class CommandState { Pending, Succeeded, Failed, TimedOut };
enum class AlarmLevel { Info, Warning, Error };

struct Classroom {
    QString id;
    QString name;
    QString location;
    QDateTime createdAt;
};

struct Device {
    QString id;
    QString classroomId;
    QString name;
    DeviceType type = DeviceType::EnvironmentSensor;
    DeviceState state = DeviceState::Offline;
    QDateTime lastSeen;
    QJsonObject attributes;
};

struct Telemetry {
    double temperature = 0;
    double humidity = 0;
    double illuminance = 0;
};

struct Command {
    QString id;
    QString action;
    QJsonObject parameters;
};

struct CommandResult {
    QString commandId;
    bool success = false;
    QString errorCode;
    QString message;
    QJsonObject attributes;
};

struct Alarm {
    QString id;
    QString deviceId;
    QString classroomId;
    AlarmLevel level = AlarmLevel::Warning;
    QString type;
    QString message;
    QDateTime createdAt;
    QDateTime acknowledgedAt;
    QString remark;
};

struct SceneAction {
    DeviceType target = DeviceType::Projector;
    QString command;
    QJsonObject parameters;
};

struct Scene {
    QString id;
    QString name;
    QString description;
    QVector<SceneAction> actions;
};

struct Schedule {
    QString id;
    QString name;
    QString classroomId;
    QString sceneId;
    QDateTime executeAt;
    QDateTime lastExecutedAt;
    bool enabled = true;
    QString executionStatus;
    QString executionResult;
};

} // namespace classpilot
