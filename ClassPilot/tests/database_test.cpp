#include "core/database/repository.h"
#include "core/database/schema.h"

#include <QCoreApplication>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>

using namespace classpilot;
using namespace classpilot::storage;

namespace {

const auto RecordedAt = QDateTime::fromString("2026-12-03T11:22:33.123+08:00", Qt::ISODateWithMs);

TelemetryRecord sample()
{
    return {"A101-ENV-01", "A101", RecordedAt, {25.6, 62, 450}, {{"note", "示例数据"}}};
}

HistoryFilter aroundSample()
{
    return {RecordedAt.addSecs(-60), RecordedAt.addSecs(60), {}, {}, 100};
}

bool inspect(const QString &path, const QString &sql, QVariant *value = nullptr)
{
    const QString name = "test-inspection";
    bool okay = false;
    {
        auto db = QSqlDatabase::addDatabase("QSQLITE", name);
        db.setDatabaseName(path);
        if (db.open()) {
            QSqlQuery query(db);
            okay = query.exec(sql);
            if (okay && value) {
                okay = query.next();
                if (okay)
                    *value = query.value(0);
            }
        }
    }
    QSqlDatabase::removeDatabase(name);
    return okay;
}

int storageProbe(const QString &action, const QString &path)
{
    Database db;
    if (!db.open(path))
        return 2;
    Repository repository(db);
    if (action == "--test-db-write")
        return repository.appendTelemetry(sample()) ? 0 : 3;
    const auto rows = repository.telemetry(aroundSample());
    if (!rows || rows->size() != 1 || rows->front().values.temperature != 25.6 ||
        rows->front().payload.value("note").toString() != "示例数据")
        return 4;
    return 0;
}

} // namespace

class DatabaseTest : public QObject {
    Q_OBJECT

private slots:
    void init()
    {
        QVERIFY(QSqlDatabase::isDriverAvailable("QSQLITE"));
    }

    void migratesV1WithoutResettingData()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto path = temp.filePath("previous.sqlite");
        for (const auto ddl : SchemaV1)
            QVERIFY(inspect(path, QString::fromLatin1(ddl)));
        QVERIFY(inspect(path, "PRAGMA user_version=1"));
        QVERIFY(inspect(path, "INSERT INTO classrooms VALUES ('A101','保留名称','一楼','2026-12-03T03:20:00.000Z')"));
        QVERIFY(inspect(path, "INSERT INTO devices(id,classroom_id,name,type)"
                              " VALUES ('A101-ENV-01','A101','环境','environment_sensor')"));
        QVERIFY(inspect(path, "INSERT INTO telemetry_records"
                              " VALUES (1,'A101-ENV-01','A101','2026-12-03T03:22:33.123Z',25.6,62,450,'{}')"));
        Database db;
        QVERIFY2(db.open(path), qPrintable(db.lastError()));
        Repository repository(db);
        const auto rooms = repository.classrooms();
        QVERIFY(rooms && rooms->size() == 1);
        QCOMPARE(rooms->front().name, QString("保留名称"));
        const auto points = repository.telemetry(aroundSample());
        QVERIFY(points && points->size() == 1);
        QCOMPARE(points->front().values.temperature, 25.6);
        QVERIFY(repository.schedules());
        QVariant version;
        QVERIFY(inspect(path, "PRAGMA user_version", &version));
        QCOMPARE(version.toInt(), SchemaVersion);
    }

    void startupSeedsAndReopens()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto path = temp.filePath("nested/classpilot.sqlite");
        Database db;
        QVERIFY2(db.open(path), qPrintable(db.lastError()));
        Repository repository(db);

        const auto rooms = repository.classrooms();
        QVERIFY(rooms);
        QCOMPARE(rooms->size(), 3);
        for (const auto &room : *rooms) {
            const auto devices = repository.devices(room.id);
            QVERIFY(devices);
            QCOMPARE(devices->size(), 5);
            for (const auto &device : *devices)
                QCOMPARE(device.state, DeviceState::Offline);
        }
        const auto scenes = repository.scenes();
        QVERIFY(scenes);
        QCOMPARE(scenes->size(), 4);
        QCOMPARE(scenes->front().name, QString("下课模式"));
        QVERIFY(!scenes->front().actions.value(0).parameters.value("power").toBool());
        QCOMPARE(scenes->front().actions.back().parameters.value("position").toInt(), 100);

        const QJsonObject attributes{{"position", 42}};
        QVERIFY(repository.updateDeviceState("A101-CURTAIN-01", RecordedAt, attributes));
        QVERIFY(!repository.updateDeviceState("A101-CURTAIN-01", RecordedAt.addSecs(-1), {}));

        // A deliberately edited seed value should survive initialization in version 1.
        QVERIFY(inspect(path, "UPDATE classrooms SET name='已编辑教室' WHERE id='A101'"));
        QVERIFY2(db.open(path), qPrintable(db.lastError()));
        const auto reopenedRooms = repository.classrooms();
        QVERIFY(reopenedRooms);
        QCOMPARE(reopenedRooms->size(), 3);
        QCOMPARE(reopenedRooms->front().name, QString("已编辑教室"));
        const auto reopenedDevices = repository.devices();
        QVERIFY(reopenedDevices);
        QCOMPARE(reopenedDevices->size(), 15);
        const auto curtain = std::find_if(reopenedDevices->cbegin(), reopenedDevices->cend(),
            [](const Device &value) { return value.id == "A101-CURTAIN-01"; });
        QVERIFY(curtain != reopenedDevices->cend());
        QCOMPARE(curtain->attributes, attributes);
        QCOMPARE(curtain->lastSeen, RecordedAt);
        QCOMPARE(curtain->state, DeviceState::Offline);
        const auto reopenedScenes = repository.scenes();
        QVERIFY(reopenedScenes);
        QCOMPARE(reopenedScenes->size(), 4);

        QVariant schema;
        QVERIFY(inspect(path, "PRAGMA user_version", &schema));
        QCOMPARE(schema.toInt(), 2);
        QVERIFY(inspect(path, "SELECT count(*) FROM sqlite_master WHERE type='table'", &schema));
        QCOMPARE(schema.toInt(), 8);
    }

    void telemetryQueriesAndConstraints()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        Database db;
        QVERIFY(db.open(temp.filePath("classpilot.sqlite")));
        Repository repository(db);

        auto record = sample();
        QVERIFY(repository.appendTelemetry(record));
        record.timestamp = RecordedAt.addSecs(1);
        record.values.temperature = 26.3;
        QVERIFY(repository.appendTelemetry(record));
        record.deviceId = "A102-ENV-01";
        QVERIFY(!repository.appendTelemetry(record)); // A102 device must not write into A101 history.
        QVERIFY(!db.lastError().isEmpty());
        record.classroomId = "A102";
        QVERIFY(repository.appendTelemetry(record));
        record.values.humidity = 150;
        QVERIFY(!repository.appendTelemetry(record));

        auto filter = aroundSample();
        filter.classroomId = "A101";
        filter.deviceId = "A101-ENV-01";
        filter.limit = 1;
        const auto history = repository.telemetry(filter);
        QVERIFY(history);
        QCOMPARE(history->size(), 1);
        QCOMPARE(history->front().values.temperature, 26.3);
        QCOMPARE(history->front().payload.value("note").toString(), QString("示例数据"));
        filter.deviceId = "未登记设备'甲";
        const auto noRows = repository.telemetry(filter);
        QVERIFY(noRows);
        QVERIFY(noRows->isEmpty());
        filter.from = filter.to.addSecs(1);
        QVERIFY(!repository.telemetry(filter));
    }

    void commandScheduleAlarmAndLogs()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        Database db;
        QVERIFY(db.open(temp.filePath("classpilot.sqlite")));
        Repository repository(db);

        CommandRecord commandRecord;
        commandRecord.deviceId = "A101-LIGHT-01";
        commandRecord.classroomId = "A101";
        commandRecord.command = {"cmd-001", "set_brightness", {{"brightness", 80}}};
        commandRecord.createdAt = RecordedAt;
        QVERIFY(repository.startCommand(commandRecord));
        QVERIFY(!repository.startCommand(commandRecord));
        QVERIFY(repository.finishCommand("cmd-001", CommandState::Succeeded, {{"success", true}},
                                         RecordedAt.addSecs(2)));
        QVERIFY(!repository.finishCommand("cmd-001", CommandState::Failed, {}, RecordedAt.addSecs(3)));

        Schedule schedule{"schedule-001", "试验课程", "A101", "class_start",
                          RecordedAt.addSecs(10), RecordedAt.addSecs(11), true};
        QVERIFY(repository.saveSchedule(schedule));
        schedule.enabled = false;
        schedule.lastExecutedAt = {};
        QVERIFY(repository.saveSchedule(schedule));

        const Alarm alarm{"alarm-001", "A101-LIGHT-01", "A101", AlarmLevel::Warning,
                          "offline", "灯光离线", RecordedAt, {}, {}};
        QVERIFY(repository.insertAlarm(alarm));
        QVERIFY(repository.acknowledgeAlarm(alarm.id, RecordedAt.addSecs(4), "已复查"));
        QVERIFY(!repository.acknowledgeAlarm(alarm.id, RecordedAt.addSecs(5), "重复确认"));

        const CommunicationLog log{"未注册设备", "未知教室", "in", "invalid", "未知报文",
                                   QStringLiteral("{bad 原文' }"), "rejected", RecordedAt};
        QVERIFY(repository.appendLog(log));

        QVERIFY(db.open(db.filePath()));
        const auto commands = repository.commands(aroundSample());
        QVERIFY(commands);
        QCOMPARE(commands->size(), 1);
        QCOMPARE(commands->front().status, CommandState::Succeeded);
        QCOMPARE(commands->front().finishedAt, RecordedAt.addSecs(2));
        QVERIFY(commands->front().result.value("success").toBool());

        const auto schedules = repository.schedules();
        QVERIFY(schedules);
        QCOMPARE(schedules->size(), 1);
        QVERIFY(!schedules->front().enabled);
        QCOMPARE(schedules->front().lastExecutedAt, RecordedAt.addSecs(11));

        const auto alarms = repository.alarms(aroundSample());
        QVERIFY(alarms);
        QCOMPARE(alarms->size(), 1);
        QCOMPARE(alarms->front().remark, QString("已复查"));
        QCOMPARE(alarms->front().acknowledgedAt, RecordedAt.addSecs(4));

        const auto logs = repository.logs(aroundSample());
        QVERIFY(logs);
        QCOMPARE(logs->size(), 1);
        QCOMPARE(logs->front().rawMessage, log.rawMessage);
    }

    void resolvesInterruptedOperationsWithoutReplaying()
    {
        QTemporaryDir temp;
        Database db;
        const auto path = temp.filePath("classpilot.sqlite");
        QVERIFY(db.open(path));
        Repository repository(db);
        const CommandRecord pending{"A101-LIGHT-01", "A101", {"pending", "set_power", {{"power", true}}},
                                    RecordedAt, CommandState::Pending, {}, {}};
        auto succeeded = pending;
        succeeded.command.id = "succeeded";
        QVERIFY(repository.startCommand(pending));
        QVERIFY(repository.startCommand(succeeded));
        QVERIFY(repository.finishCommand("succeeded", CommandState::Succeeded, {}, RecordedAt.addSecs(1)));

        QVERIFY(repository.saveSchedule({"started", "运行中", "A101", "class_start", RecordedAt, {}, true, {}, {}}));
        QVERIFY(repository.saveSchedule({"waiting", "待执行", "A101", "class_start", RecordedAt, {}, true, {}, {}}));
        QVERIFY(repository.claimSchedule("started", RecordedAt));

        QVERIFY2(db.open(path), qPrintable(db.lastError()));
        const auto commands = repository.commands(aroundSample());
        QVERIFY(commands && commands->size() == 2);
        QCOMPARE(commands->front().status, CommandState::Succeeded);
        QCOMPARE(commands->back().status, CommandState::Failed);
        QVERIFY(commands->back().result.value("message").toString().contains("未确认"));
        QVERIFY(commands->back().finishedAt.isValid());
        const auto schedules = repository.schedules();
        QVERIFY(schedules && schedules->size() == 2);
        QCOMPARE(schedules->front().executionStatus, QString("interrupted"));
        QVERIFY(!schedules->front().enabled);
        QVERIFY(!repository.claimSchedule("started", RecordedAt.addSecs(1)));
        QVERIFY(schedules->back().enabled);
        QVERIFY(repository.deleteSchedule("started"));
    }

    void rejectsUnusablePath()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        Database db;
        QVERIFY(!db.open(temp.path()));
        QVERIFY(db.lastError().contains("目录"));
        QVERIFY(!db.open(":memory:"));
        QVERIFY(db.lastError().contains("本地"));
        QVERIFY(db.open(temp.filePath("recovered.sqlite")));
        QVERIFY(db.lastError().isEmpty());
    }

    void rejectsAnotherOwnerForTheSameFile()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto path = temp.filePath("classpilot.sqlite");
        Database other;
        {
            Database active;
            QVERIFY(active.open(path));
            QProcess probe;
            probe.start(QCoreApplication::applicationFilePath(), {"--test-db-write", path});
            QVERIFY(probe.waitForFinished(5000));
            QCOMPARE(probe.exitStatus(), QProcess::NormalExit);
            QCOMPARE(probe.exitCode(), 2);
            QVERIFY(!other.open(path));
            QVERIFY(other.lastError().contains("另一个 ClassPilot"));
            QVERIFY(other.open(temp.filePath("separate.sqlite")));
        }
        QVERIFY(other.open(path));
        Repository repository(other);
        const auto rows = repository.telemetry(aroundSample());
        QVERIFY(rows && rows->isEmpty());
    }

    void rejectsUnknownSchemaVersion()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto path = temp.filePath("future.sqlite");
        QVERIFY(inspect(path, "PRAGMA user_version=999"));
        Database db;
        QVERIFY(!db.open(path));
        QVERIFY(db.lastError().contains("999"));
        QVariant version;
        QVERIFY(inspect(path, "PRAGMA user_version", &version));
        QCOMPARE(version.toInt(), 999);
    }

    void rejectsDatabaseMarkedMigratedWithoutScheduleFields()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto path = temp.filePath("incomplete.sqlite");
        for (const auto ddl : SchemaV1)
            QVERIFY(inspect(path, QString::fromLatin1(ddl)));
        QVERIFY(inspect(path, "PRAGMA user_version=2"));
        Database db;
        QVERIFY(!db.open(path));
        QVERIFY(db.lastError().contains("execution_status"));
        QVariant columns;
        QVERIFY(inspect(path, "SELECT count(*) FROM pragma_table_info('schedules') WHERE name='execution_status'", &columns));
        QCOMPARE(columns.toInt(), 0);
    }

    void initializationRollsBackOnSchemaConflict()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto path = temp.filePath("conflict.sqlite");
        QVERIFY(inspect(path, "CREATE TABLE scenes(id TEXT PRIMARY KEY)"));
        Database db;
        QVERIFY(!db.open(path));
        QVERIFY(db.lastError().contains("scenes"));
        QVariant tables;
        QVERIFY(inspect(path, "SELECT count(*) FROM sqlite_master WHERE type='table' AND name='scenes'", &tables));
        QCOMPARE(tables.toInt(), 1);
        QVERIFY(inspect(path, "SELECT count(*) FROM sqlite_master WHERE type='table'", &tables));
        QCOMPARE(tables.toInt(), 1);
        QVERIFY(inspect(path, "PRAGMA user_version", &tables));
        QCOMPARE(tables.toInt(), 0);
    }

    void persistsAcrossProcesses()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto path = temp.filePath("durable.sqlite");
        for (const QString &mode : {QString("--test-db-write"), QString("--test-db-read")}) {
            QProcess probe;
            probe.start(QCoreApplication::applicationFilePath(), {mode, path});
            QVERIFY(probe.waitForStarted(5000));
            QVERIFY(probe.waitForFinished(7000));
            QCOMPARE(probe.exitStatus(), QProcess::NormalExit);
            const QByteArray details = probe.readAllStandardError() + probe.readAllStandardOutput();
            QVERIFY2(probe.exitCode() == 0, details.constData());
        }
    }
};

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() == 3 && (args[1] == "--test-db-write" || args[1] == "--test-db-read"))
        return storageProbe(args[1], args[2]);

    DatabaseTest tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "database_test.moc"
