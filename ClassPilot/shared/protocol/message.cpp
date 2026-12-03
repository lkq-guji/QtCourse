#include "protocol/message.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

#include <algorithm>
#include <array>

namespace classpilot::protocol {
namespace {

constexpr auto SchemaVersion = "1.0";

struct DeviceName {
    DeviceType type;
    const char *name;
};

constexpr std::array deviceNames{
    DeviceName{DeviceType::Projector, "projector"},
    DeviceName{DeviceType::Light, "light"},
    DeviceName{DeviceType::AirConditioner, "air_conditioner"},
    DeviceName{DeviceType::Curtain, "curtain"},
    DeviceName{DeviceType::EnvironmentSensor, "environment_sensor"}
};

ProtocolError invalidField(const QString &name, const QString &expectation)
{
    return {ErrorCode::InvalidField, name + ": " + expectation};
}

bool nonEmptyText(const QJsonValue &value)
{
    return value.isString() && !value.toString().trimmed().isEmpty();
}

bool inRange(const QJsonValue &value, double low, double high)
{
    return value.isDouble() && value.toDouble() >= low && value.toDouble() <= high;
}

bool validMode(const QJsonValue &value)
{
    const auto mode = value.toString();
    return mode == "cool" || mode == "heat" || mode == "auto" || mode == "fan";
}

QString invalidStateField(const QJsonObject &object)
{
    if (object.contains("power") && !object.value("power").isBool())
        return "power";
    for (const auto name : {"brightness", "position", "humidity"}) {
        if (object.contains(name) && !inRange(object.value(name), 0, 100))
            return QString::fromLatin1(name);
    }
    if (object.contains("target_temperature") && !inRange(object.value("target_temperature"), 16, 30))
        return "target_temperature";
    if (object.contains("current_temperature") && !inRange(object.value("current_temperature"), -50, 80))
        return "current_temperature";
    if (object.contains("temperature") && !inRange(object.value("temperature"), 10, 40))
        return "temperature";
    if (object.contains("illuminance") && !inRange(object.value("illuminance"), 0, 2000))
        return "illuminance";
    if (object.contains("lamp_hours") && !inRange(object.value("lamp_hours"), 0, MaxSequence))
        return "lamp_hours";
    if (object.contains("mode") && !validMode(object.value("mode")))
        return "mode";
    if (object.contains("status")) {
        const auto status = object.value("status").toString();
        if (status != "off" && status != "starting" && status != "on" && status != "error")
            return "status";
    }
    if (object.contains("motion")) {
        const auto motion = object.value("motion").toString();
        if (motion != "stopped" && motion != "opening" && motion != "closing")
            return "motion";
    }
    return {};
}

using BodyResult = std::variant<Payload, ProtocolError>;

BodyResult decodeCommand(const QJsonObject &object)
{
    if (!nonEmptyText(object.value("command_id")))
        return invalidField("command_id", "expected non-empty text");
    if (!object.value("params").isObject())
        return invalidField("params", "expected an object");

    const auto action = object.value("command").toString();
    const auto params = object.value("params").toObject();
    if (action == "set_power") {
        if (!params.value("power").isBool())
            return invalidField("params.power", "expected a boolean");
    } else if (action == "set_temperature") {
        if (!inRange(params.value("temperature"), 16, 30))
            return invalidField("params.temperature", "expected a number in [16, 30]");
    } else if (action == "set_mode") {
        if (!validMode(params.value("mode")))
            return invalidField("params.mode", "expected cool, heat, auto or fan");
    } else if (action == "set_brightness") {
        if (!inRange(params.value("brightness"), 0, 100))
            return invalidField("params.brightness", "expected a number in [0, 100]");
    } else if (action == "set_position") {
        if (!inRange(params.value("position"), 0, 100))
            return invalidField("params.position", "expected a number in [0, 100]");
    } else {
        return invalidField("command", "expected a supported command");
    }
    return Payload{Command{object.value("command_id").toString(), action, params}};
}

BodyResult decodeRegistration(const QJsonObject &body)
{
    const auto type = body.value("device_type").toString();
    const auto match = std::find_if(deviceNames.begin(), deviceNames.end(), [&](const DeviceName &entry) {
        return type == entry.name;
    });
    if (match == deviceNames.end())
        return invalidField("payload.device_type", "expected a supported type");
    if (!nonEmptyText(body.value("device_name")))
        return invalidField("payload.device_name", "expected non-empty text");
    if (!body.value("capabilities").isArray())
        return invalidField("payload.capabilities", "expected an array");

    QStringList capabilities;
    for (const auto &capability : body.value("capabilities").toArray()) {
        if (!nonEmptyText(capability))
            return invalidField("payload.capabilities", "expected only non-empty strings");
        capabilities.append(capability.toString());
    }
    return Payload{Registration{match->type, body.value("device_name").toString(), capabilities}};
}

BodyResult decodeResult(const QJsonObject &fields, const QJsonObject &attributes, bool registration)
{
    const QString prefix = registration ? "payload." : "";
    const auto success = fields.value("success");
    const auto error = fields.value("error_code");
    const auto message = fields.value("message");
    if (!success.isBool())
        return invalidField(prefix + "success", "expected a boolean");
    if (success.toBool() ? !error.isNull() : !nonEmptyText(error))
        return invalidField(prefix + "error_code", "expected null for success or non-empty text for failure");
    if (!message.isString())
        return invalidField(prefix + "message", "expected a string");

    if (registration)
        return Payload{RegistrationAck{success.toBool(), error.toString(), message.toString()}};

    const auto id = fields.value("command_id");
    if (!nonEmptyText(id))
        return invalidField("command_id", "expected non-empty text");
    const auto invalid = invalidStateField(attributes);
    if (!invalid.isEmpty())
        return invalidField("payload." + invalid, "invalid device attribute");
    return Payload{CommandResult{id.toString(), success.toBool(), error.toString(), message.toString(), attributes}};
}

BodyResult decodeBody(const QString &type, const QJsonObject &object)
{
    if (type == "command")
        return decodeCommand(object);

    static const QStringList bodyTypes{"register", "register_ack", "heartbeat", "telemetry", "status", "ack", "event"};
    if (!bodyTypes.contains(type))
        return ProtocolError{ErrorCode::UnknownMessageType, "Unsupported msg_type: " + type};
    if (!object.value("payload").isObject())
        return invalidField("payload", "expected an object");

    const auto body = object.value("payload").toObject();
    if (type == "register")
        return decodeRegistration(body);
    if (type == "register_ack")
        return decodeResult(body, {}, true);
    if (type == "heartbeat")
        return Payload{Heartbeat{}};
    if (type == "telemetry") {
        if (!inRange(body.value("temperature"), 10, 40))
            return invalidField("payload.temperature", "expected a number in [10, 40]");
        if (!inRange(body.value("humidity"), 0, 100))
            return invalidField("payload.humidity", "expected a number in [0, 100]");
        if (!inRange(body.value("illuminance"), 0, 2000))
            return invalidField("payload.illuminance", "expected a number in [0, 2000]");
        return Payload{Telemetry{body.value("temperature").toDouble(), body.value("humidity").toDouble(),
                                 body.value("illuminance").toDouble()}};
    }
    if (type == "status") {
        if (body.isEmpty())
            return invalidField("payload", "expected device attributes");
        const auto invalid = invalidStateField(body);
        if (!invalid.isEmpty())
            return invalidField("payload." + invalid, "invalid device attribute");
        return Payload{Status{body}};
    }
    if (type == "ack")
        return decodeResult(object, body, false);

    if (!nonEmptyText(body.value("event_type")))
        return invalidField("payload.event_type", "expected non-empty text");
    if (!nonEmptyText(body.value("message")))
        return invalidField("payload.message", "expected non-empty text");
    return Payload{DeviceEvent{body.value("event_type").toString(), body.value("message").toString()}};
}

DecodeResult decodeObject(const QJsonObject &object)
{
    if (!nonEmptyText(object.value("schema_version")))
        return invalidField("schema_version", "expected a version string");
    if (object.value("schema_version").toString() != SchemaVersion)
        return ProtocolError{ErrorCode::UnsupportedVersion, QStringLiteral("Only schema_version 1.0 is supported")};
    for (const auto name : {"device_id", "classroom_id", "msg_type"}) {
        if (!nonEmptyText(object.value(name)))
            return invalidField(QString::fromLatin1(name), "expected non-empty text");
    }

    const auto sequence = object.value("seq").toInteger(-1);
    if (sequence < 0 || sequence > MaxSequence)
        return invalidField("seq", "expected an integer in [0, 9007199254740991]");

    const auto timestampText = object.value("timestamp").toString();
    static const QRegularExpression zonedTimestamp(
        QStringLiteral(R"(^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}(?:\.\d{1,3})?(?:Z|[+-](?:[01]\d|2[0-3]):[0-5]\d)$)"));
    const auto timestamp = zonedTimestamp.match(timestampText).hasMatch()
        ? QDateTime::fromString(timestampText, Qt::ISODateWithMs) : QDateTime{};
    if (!timestamp.isValid())
        return invalidField("timestamp", "expected valid ISO 8601 with Z or an offset");

    auto body = decodeBody(object.value("msg_type").toString(), object);
    if (auto error = std::get_if<ProtocolError>(&body))
        return *error;
    return Message{object.value("device_id").toString(), object.value("classroom_id").toString(),
                   timestamp, sequence, std::get<Payload>(std::move(body))};
}

QJsonObject resultFields(bool success, const QString &error, const QString &message)
{
    return {{"success", success}, {"error_code", error.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(error)},
            {"message", message}};
}

struct WriteBody {
    QJsonObject &object;

    void insert(const char *type, const QJsonObject &body) const
    {
        object.insert("msg_type", QString::fromLatin1(type));
        object.insert("payload", body);
    }

    void operator()(const Registration &value) const
    {
        QString type;
        for (const auto &entry : deviceNames) {
            if (entry.type == value.type)
                type = QString::fromLatin1(entry.name);
        }
        insert("register", {{"device_type", type}, {"device_name", value.name},
                            {"capabilities", QJsonArray::fromStringList(value.capabilities)}});
    }
    void operator()(const RegistrationAck &value) const
    {
        insert("register_ack", resultFields(value.success, value.errorCode, value.message));
    }
    void operator()(Heartbeat) const { insert("heartbeat", {}); }
    void operator()(const Telemetry &value) const
    {
        insert("telemetry", {{"temperature", value.temperature}, {"humidity", value.humidity},
                             {"illuminance", value.illuminance}});
    }
    void operator()(const Status &value) const { insert("status", value.attributes); }
    void operator()(const Command &value) const
    {
        object.insert("msg_type", "command");
        object.insert("command_id", value.id);
        object.insert("command", value.action);
        object.insert("params", value.parameters);
    }
    void operator()(const CommandResult &value) const
    {
        insert("ack", value.attributes);
        object.insert("command_id", value.commandId);
        const auto fields = resultFields(value.success, value.errorCode, value.message);
        for (auto field = fields.constBegin(); field != fields.constEnd(); ++field)
            object.insert(field.key(), field.value());
    }
    void operator()(const DeviceEvent &value) const
    {
        insert("event", {{"event_type", value.type}, {"message", value.message}});
    }
};

} // namespace

DecodeResult decode(QByteArrayView body)
{
    if (body.size() > MaxFrameBytes)
        return ProtocolError{ErrorCode::FrameTooLarge, QStringLiteral("JSON body exceeds 65536 bytes")};

    if (!body.isValidUtf8())
        return ProtocolError{ErrorCode::InvalidJson, QStringLiteral("JSON body is not valid UTF-8")};

    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(QByteArray::fromRawData(body.data(), body.size()), &error);
    if (error.error != QJsonParseError::NoError)
        return ProtocolError{ErrorCode::InvalidJson, error.errorString()};
    if (!document.isObject())
        return ProtocolError{ErrorCode::InvalidJson, QStringLiteral("Expected a JSON object")};
    return decodeObject(document.object());
}

EncodeResult encode(const Message &message)
{
    QJsonObject object{{"schema_version", SchemaVersion}, {"device_id", message.deviceId},
                       {"classroom_id", message.classroomId}, {"seq", message.sequence},
                       {"timestamp", message.timestamp.toUTC().toString(Qt::ISODateWithMs)}};
    std::visit(WriteBody{object}, message.payload);
    const auto result = decodeObject(object);
    if (const auto error = std::get_if<ProtocolError>(&result))
        return *error;

    auto line = QJsonDocument(object).toJson(QJsonDocument::Compact);
    if (line.size() > MaxFrameBytes)
        return ProtocolError{ErrorCode::FrameTooLarge, QStringLiteral("JSON body exceeds 65536 bytes")};
    line.append('\n');
    return line;
}

} // namespace classpilot::protocol
