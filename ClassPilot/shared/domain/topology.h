#pragma once

#include "domain/models.h"

namespace classpilot {

inline QVector<Classroom> demoClassrooms()
{
    return {{"A101", QStringLiteral("第一多媒体教室"), QStringLiteral("A 栋 101"), {}},
            {"A102", QStringLiteral("第二多媒体教室"), QStringLiteral("A 栋 102"), {}},
            {"A103", QStringLiteral("自习教室"), QStringLiteral("A 栋 103"), {}}};
}

inline QVector<Device> demoDevices()
{
    const struct { DeviceType type; const char *code; const char *label; } kinds[] = {
        {DeviceType::Projector, "PROJ", "投影仪"}, {DeviceType::Light, "LIGHT", "灯光"},
        {DeviceType::AirConditioner, "AC", "空调"}, {DeviceType::Curtain, "CURTAIN", "窗帘"},
        {DeviceType::EnvironmentSensor, "ENV", "环境传感器"}
    };
    QVector<Device> devices;
    for (const auto &room : demoClassrooms()) {
        for (const auto &kind : kinds) {
            devices.append({room.id + '-' + kind.code + "-01", room.id,
                            QString::fromUtf8(kind.label), kind.type, DeviceState::Offline, {}, {}});
        }
    }
    return devices;
}

} // namespace classpilot
