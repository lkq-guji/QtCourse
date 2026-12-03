#pragma once

#include "domain/models.h"

#include <array>
#include <optional>

namespace classpilot {

struct DeviceTypeName {
    DeviceType type;
    const char *name;
};

inline constexpr std::array DeviceTypeNames{
    DeviceTypeName{DeviceType::Projector, "projector"},
    DeviceTypeName{DeviceType::Light, "light"},
    DeviceTypeName{DeviceType::AirConditioner, "air_conditioner"},
    DeviceTypeName{DeviceType::Curtain, "curtain"},
    DeviceTypeName{DeviceType::EnvironmentSensor, "environment_sensor"}
};

inline QString deviceTypeName(DeviceType type)
{
    for (const auto &entry : DeviceTypeNames)
        if (entry.type == type)
            return QString::fromLatin1(entry.name);
    return {};
}

inline std::optional<DeviceType> deviceTypeFromName(const QString &name)
{
    for (const auto &entry : DeviceTypeNames)
        if (name == entry.name)
            return entry.type;
    return std::nullopt;
}

} // namespace classpilot
