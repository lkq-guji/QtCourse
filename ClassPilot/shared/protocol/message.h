#pragma once

#include "domain/models.h"

#include <QByteArray>
#include <QByteArrayView>
#include <QStringList>
#include <variant>

namespace classpilot::protocol {

inline constexpr qsizetype MaxFrameBytes = 64 * 1024;
inline constexpr qint64 MaxSequence = 9'007'199'254'740'991LL;

struct Registration {
    DeviceType type = DeviceType::EnvironmentSensor;
    QString name;
    QStringList capabilities;
};

struct RegistrationAck {
    bool success = false;
    QString errorCode;
    QString message;
};

struct Heartbeat {};

struct Status {
    QJsonObject attributes;
};

struct DeviceEvent {
    QString type;
    QString message;
};

using Payload = std::variant<Registration, RegistrationAck, Heartbeat, Telemetry,
                             Status, Command, CommandResult, DeviceEvent>;

struct Message {
    QString deviceId;
    QString classroomId;
    QDateTime timestamp;
    qint64 sequence = 0;
    Payload payload;
};

enum class ErrorCode { InvalidJson, InvalidField, UnsupportedVersion, UnknownMessageType, FrameTooLarge };

struct ProtocolError {
    ErrorCode code;
    QString detail;
};

using DecodeResult = std::variant<Message, ProtocolError>;
using EncodeResult = std::variant<QByteArray, ProtocolError>;

// Parse one JSON body. The framer removes the delimiter before calling this.
DecodeResult decode(QByteArrayView body);
// Encode one UTF-8 JSON body and append its LF delimiter.
EncodeResult encode(const Message &message);

} // namespace classpilot::protocol
