#include "protocol/json_line_framer.h"

#include <QJsonDocument>
#include <QtTest>

using namespace classpilot;
using namespace classpilot::protocol;

namespace {

QJsonObject message(const char *type, const QJsonObject &body = {})
{
    return {{"schema_version", "1.0"}, {"device_id", "A101-ENV-01"}, {"classroom_id", "A101"},
            {"msg_type", QString::fromLatin1(type)}, {"timestamp", "2026-12-07T08:30:00+08:00"},
            {"seq", 1}, {"payload", body}};
}

QByteArray json(const QJsonObject &object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

QJsonObject telemetry()
{
    return {{"temperature", 25.6}, {"humidity", 62.0}, {"illuminance", 450}};
}

QJsonObject command(const char *action, const QJsonObject &params)
{
    auto object = message("command");
    object.remove("payload");
    object.insert("command_id", "cmd-unique-id");
    object.insert("command", QString::fromLatin1(action));
    object.insert("params", params);
    return object;
}

QJsonObject ack(bool success)
{
    auto object = message("ack", {{"power", true}, {"target_temperature", 25}});
    object.insert("command_id", "cmd-unique-id");
    object.insert("success", success);
    object.insert("error_code", success ? QJsonValue(QJsonValue::Null) : QJsonValue("device_error"));
    object.insert("message", success ? "命令执行成功" : "设备拒绝");
    return object;
}

} // namespace

class ProtocolTest : public QObject {
    Q_OBJECT

private slots:
    void roundTrip_data()
    {
        QTest::addColumn<QJsonObject>("input");
        QTest::addColumn<int>("variantIndex");
        QTest::newRow("register") << message("register", {{"device_type", "environment_sensor"},
            {"device_name", "A101环境传感器"}, {"capabilities", QJsonArray{"temperature", "humidity", "illuminance"}}}) << 0;
        QTest::newRow("register-ack") << message("register_ack", {{"success", true},
            {"error_code", QJsonValue::Null}, {"message", "已注册"}}) << 1;
        QTest::newRow("register-rejected") << message("register_ack", {{"success", false},
            {"error_code", "unknown_device"}, {"message", "设备未登记"}}) << 1;
        QTest::newRow("heartbeat") << message("heartbeat") << 2;
        QTest::newRow("telemetry") << message("telemetry", telemetry()) << 3;
        QTest::newRow("status") << message("status", {{"power", true}, {"mode", "cool"},
            {"current_temperature", 28.8}, {"target_temperature", 25}}) << 4;
        QTest::newRow("command-temperature") << command("set_temperature", {{"temperature", 25}}) << 5;
        QTest::newRow("command-power") << command("set_power", {{"power", false}}) << 5;
        QTest::newRow("command-mode") << command("set_mode", {{"mode", "fan"}}) << 5;
        QTest::newRow("command-brightness") << command("set_brightness", {{"brightness", 100}}) << 5;
        QTest::newRow("command-position") << command("set_position", {{"position", 0}}) << 5;
        QTest::newRow("ack") << ack(true) << 6;
        QTest::newRow("ack-failed") << ack(false) << 6;
        QTest::newRow("event") << message("event", {{"event_type", "state_changed"}, {"message", "状态\n已更新"}}) << 7;
    }

    void roundTrip()
    {
        QFETCH(QJsonObject, input);
        QFETCH(int, variantIndex);
        const auto parsed = decode(json(input));
        if (const auto *error = std::get_if<ProtocolError>(&parsed))
            QFAIL(qPrintable(error->detail));

        const auto &envelope = std::get<Message>(parsed);
        QCOMPARE(envelope.payload.index(), size_t(variantIndex));
        QCOMPARE(envelope.deviceId, QStringLiteral("A101-ENV-01"));
        QCOMPARE(envelope.classroomId, QStringLiteral("A101"));
        QCOMPARE(envelope.sequence, 1);
        QCOMPARE(envelope.timestamp.toOffsetFromUtc(8 * 3600).toString(Qt::ISODate),
                 QStringLiteral("2026-12-07T08:30:00+08:00"));

        const auto output = encode(envelope);
        if (const auto *error = std::get_if<ProtocolError>(&output))
            QFAIL(qPrintable(error->detail));
        const auto &wire = std::get<QByteArray>(output);
        QVERIFY(wire.endsWith('\n'));
        QCOMPARE(wire.count('\n'), 1);

        const auto outputObject = QJsonDocument::fromJson(wire).object();
        input.insert("timestamp", "2026-12-07T00:30:00.000Z");
        QCOMPARE(outputObject, input);
        const auto reparsed = decode(QByteArrayView(wire).chopped(1));
        QVERIFY(std::holds_alternative<Message>(reparsed));
        QCOMPARE(std::get<Message>(reparsed).timestamp, envelope.timestamp);
    }

    void invalidFields_data()
    {
        QTest::addColumn<QJsonObject>("input");
        QTest::addColumn<int>("code");
        QTest::addColumn<QString>("detail");
        const auto add = [](const char *tag, QJsonObject input, const char *field, QJsonValue value,
                            const char *detail, ErrorCode code = ErrorCode::InvalidField) {
            input.insert(QString::fromLatin1(field), value);
            QTest::newRow(tag) << input << int(code) << QString::fromLatin1(detail);
        };
        const auto base = message("heartbeat");
        const auto missing = QJsonValue(QJsonValue::Undefined);
        add("no-id", base, "device_id", missing, "device_id");
        add("blank-id", base, "device_id", " ", "device_id");
        add("numeric-classroom", base, "classroom_id", 12, "classroom_id");
        add("wrong-version", base, "schema_version", "2.0", "schema_version", ErrorCode::UnsupportedVersion);
        add("version-not-string", base, "schema_version", 1, "schema_version");
        add("unknown-message", base, "msg_type", "test_message", "msg_type", ErrorCode::UnknownMessageType);
        add("seq-fraction", base, "seq", 3.5, "seq");
        add("seq-negative", base, "seq", -1, "seq");
        add("seq-bool", base, "seq", true, "seq");
        add("seq-too-large", base, "seq", MaxSequence + 1, "seq");
        add("no-time-zone", base, "timestamp", "2026-12-07T08:00:00", "timestamp");
        add("invalid-date", base, "timestamp", "2026-02-30T08:00:00Z", "timestamp");
        add("bad-offset", base, "timestamp", "2026-12-07T08:00:00+01:99", "timestamp");
        add("no-payload", base, "payload", missing, "payload");
        add("wrong-payload", base, "payload", QJsonArray{}, "payload");
        add("bad-device-type", message("register"), "payload", QJsonObject{{"device_type", "unknown"}}, "device_type");
        add("bad-capability", message("register"), "payload", QJsonObject{
            {"device_type", "projector"}, {"device_name", "设备"}, {"capabilities", QJsonArray{1}}}, "capabilities");
        add("telemetry-range", message("telemetry"), "payload", QJsonObject{
            {"temperature", 25}, {"humidity", 101}, {"illuminance", 500}}, "humidity");
        add("telemetry-type", message("telemetry"), "payload", QJsonObject{
            {"temperature", "25"}, {"humidity", 80}, {"illuminance", 500}}, "temperature");
        add("invalid-status", message("status"), "payload", QJsonObject{{"power", "true"}}, "power");
        add("invalid-command-value", command("set_position", {}), "params", QJsonObject{{"position", 101}}, "position");
        add("unknown-command", command("unknown", {}), "command", "unknown", "command");
        add("bad-ack", ack(true), "error_code", "unexpected", "error_code");
        add("failure-without-code", ack(false), "error_code", QJsonValue::Null, "error_code");
        add("missing-ack-id", ack(true), "command_id", missing, "command_id");
        add("wrong-event-type", message("event"), "payload", QJsonObject{{"event_type", 5}}, "event_type");
    }

    void invalidFields()
    {
        QFETCH(QJsonObject, input);
        QFETCH(int, code);
        QFETCH(QString, detail);
        const auto result = decode(json(input));
        QVERIFY(std::holds_alternative<ProtocolError>(result));
        QCOMPARE(int(std::get<ProtocolError>(result).code), code);
        QVERIFY(std::get<ProtocolError>(result).detail.contains(detail));
    }

    void invalidJson()
    {
        for (const QByteArray &body : {QByteArray("{"), QByteArray("[]"), QByteArray()}) {
            const auto result = decode(body);
            QVERIFY(std::holds_alternative<ProtocolError>(result));
            QCOMPARE(std::get<ProtocolError>(result).code, ErrorCode::InvalidJson);
        }
        const QByteArray invalidUtf8 = QByteArray("{\"id\":\"") + char(0xc3) + "\"}";
        const auto result = decode(invalidUtf8);
        QVERIFY(std::holds_alternative<ProtocolError>(result));
        QCOMPARE(std::get<ProtocolError>(result).code, ErrorCode::InvalidJson);
    }

    void encodeErrors()
    {
        Message value{"A101-ENV-01", "A101", QDateTime::currentDateTimeUtc(), 0, Telemetry{25, -1, 100}};
        const auto invalid = encode(value);
        QVERIFY(std::holds_alternative<ProtocolError>(invalid));
        QCOMPARE(std::get<ProtocolError>(invalid).code, ErrorCode::InvalidField);

        value.payload = DeviceEvent{"test", QString(MaxFrameBytes, 'a')};
        const auto oversized = encode(value);
        QVERIFY(std::holds_alternative<ProtocolError>(oversized));
        QCOMPARE(std::get<ProtocolError>(oversized).code, ErrorCode::FrameTooLarge);

        const auto rejected = decode(QByteArray(MaxFrameBytes + 1, 'x'));
        QVERIFY(std::holds_alternative<ProtocolError>(rejected));
        QCOMPARE(std::get<ProtocolError>(rejected).code, ErrorCode::FrameTooLarge);
    }

    void streamFragmentation()
    {
        const auto first = json(message("event", {{"event_type", "test"}, {"message", "分片"}}));
        const auto second = json(message("heartbeat"));
        const auto input = first + "\n\n \r\n" + second + "\r\n";

        JsonLineFramer coalesced;
        const auto batch = coalesced.push(input);
        QVERIFY(!batch.error);
        QCOMPARE(batch.frames, (QList<QByteArray>{first, second}));

        JsonLineFramer fragmented;
        QList<QByteArray> reconstructed;
        for (char byte : input) {
            const auto received = fragmented.push(QByteArrayView(&byte, 1));
            QVERIFY(!received.error);
            reconstructed.append(received.frames);
        }
        QCOMPARE(reconstructed, batch.frames);
        QVERIFY(std::holds_alternative<Message>(decode(reconstructed.first())));
    }

    void streamLimits()
    {
        const QByteArray boundary(MaxFrameBytes, 'x');
        JsonLineFramer framer;
        QVERIFY(!framer.push(boundary).error);
        QVERIFY(!framer.push("\r").error);
        const auto exact = framer.push("\n");
        QVERIFY(!exact.error);
        QCOMPARE(exact.frames, (QList<QByteArray>{boundary}));

        QVERIFY(!framer.push(boundary).error);
        const auto overflow = framer.push("x");
        QVERIFY(overflow.error);
        QCOMPARE(overflow.error->code, ErrorCode::FrameTooLarge);
        const auto ignored = framer.push("{}\n");
        QVERIFY(ignored.frames.isEmpty());
        QVERIFY(ignored.error);
        framer.reset();

        const auto mixed = framer.push(QByteArray("{}\n") + boundary + "x\n{}\n");
        QCOMPARE(mixed.frames, (QList<QByteArray>{"{}"}));
        QVERIFY(mixed.error);

        framer.reset();
        const auto recovered = framer.push(QByteArray(boundary) + "\n{}\n");
        QVERIFY(!recovered.error);
        QCOMPARE(recovered.frames, (QList<QByteArray>{boundary, "{}"}));
    }

    void parsingKeepsValidFollowingFrame()
    {
        JsonLineFramer framer;
        const auto batch = framer.push(QByteArray("bad json\n") + json(message("heartbeat")) + "\n");
        QVERIFY(!batch.error);
        QCOMPARE(batch.frames.size(), 2);
        QVERIFY(std::holds_alternative<ProtocolError>(decode(batch.frames[0])));
        QVERIFY(std::holds_alternative<Message>(decode(batch.frames[1])));
    }
};

QTEST_APPLESS_MAIN(ProtocolTest)
#include "protocol_test.moc"
