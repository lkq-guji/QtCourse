#include "database.h"
#include "schema.h"
#include "domain/device_type.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSqlError>
#include <QStandardPaths>
#include <QUuid>

namespace classpilot::storage {

Database::~Database()
{
    close();
}

QString Database::defaultPath()
{
    const auto directory = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return directory.isEmpty() ? QString{} : QDir(directory).filePath("classpilot.sqlite");
}

bool Database::open(const QString &filePath)
{
    close();
    error.clear();
    path.clear();
    if (filePath.trimmed().isEmpty() || filePath == ":memory:" || filePath.startsWith("file:"))
        return fail("打开数据库", "需要有效的本地 SQLite 文件路径");

    const QFileInfo file(filePath);
    path = file.absoluteFilePath();
    if (!QSqlDatabase::isDriverAvailable("QSQLITE"))
        return fail("打开数据库", "找不到 QSQLITE 驱动，请检查 Qt 的 sqldrivers 目录");
    if (file.isDir())
        return fail("打开数据库", "目标路径是一个目录");
    if (!QDir().mkpath(file.absolutePath()))
        return fail("创建数据库目录", QDir::toNativeSeparators(file.absolutePath()));

    // Use the canonical location so a relative path or directory link shares the same lock.
    const auto canonical = file.canonicalFilePath();
    path = canonical.isEmpty() ? QDir(file.dir().canonicalPath()).filePath(file.fileName()) : canonical;
    owner = std::make_unique<QLockFile>(path + ".classpilot.lock");
    owner->setStaleLockTime(0);
    if (!owner->tryLock()) {
        const auto lockError = owner->error();
        owner.reset();
        return fail("锁定数据库", lockError == QLockFile::LockFailedError ?
                     "该数据库已由另一个 ClassPilot 实例打开" : "无法在数据库旁创建锁文件");
    }

    connection = QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString(QUuid::WithoutBraces));
    connection.setDatabaseName(path);
    connection.setConnectOptions("QSQLITE_BUSY_TIMEOUT=3000");
    if (!connection.open()) {
        fail("打开数据库", connection.lastError().text());
        close();
        return false;
    }
    if (!execute("PRAGMA foreign_keys = ON", {}, "启用外键") || !initialize()) {
        close();
        return false;
    }
    return true;
}

void Database::close()
{
    if (connection.isValid()) {
        const auto name = connection.connectionName();
        connection.close();
        connection = QSqlDatabase{};
        QSqlDatabase::removeDatabase(name);
    }
    owner.reset();
}

bool Database::fail(const QString &operation, const QString &detail)
{
    error = operation + "：" + detail;
    qWarning().noquote() << error << path;
    return false;
}

std::optional<QSqlQuery> Database::execute(const QString &sql, const QVariantList &binds,
                                           const QString &operation)
{
    error.clear();
    if (!connection.isOpen()) {
        fail(operation, "数据库连接尚未打开");
        return std::nullopt;
    }
    QSqlQuery query(connection);
    if (!query.prepare(sql)) {
        fail(operation, query.lastError().text());
        return std::nullopt;
    }
    for (const auto &value : binds)
        query.addBindValue(value);
    if (!query.exec()) {
        fail(operation, query.lastError().text());
        return std::nullopt;
    }
    return query;
}

bool Database::initialize()
{
    if (!execute("BEGIN IMMEDIATE", {}, "开始数据库初始化"))
        return false;

    const bool ready = [this] {
        auto version = execute("PRAGMA user_version", {}, "读取数据库版本");
        if (!version)
            return false;
        if (!version->next())
            return fail("读取数据库版本", version->lastError().text());
        const int current = version->value(0).toInt();
        version->finish();

        if (current == 1 || current == SchemaVersion) {
            const auto tables = connection.tables(QSql::Tables);
            for (const auto name : {"classrooms", "devices", "telemetry_records", "command_records",
                                    "scenes", "schedules", "alarms", "communication_logs"}) {
                if (!tables.contains(QString::fromLatin1(name)))
                    return fail("校验数据库结构", QString("缺少数据表 %1").arg(QString::fromLatin1(name)));
            }
        } else if (current == 0) {
            for (const auto sql : SchemaV1)
                if (!execute(QString::fromLatin1(sql), {}, "创建数据库结构"))
                    return false;
            if (!seed())
                return false;
        } else {
            return fail("校验数据库版本", QString("不支持版本 %1，当前程序使用版本 %2").arg(current).arg(SchemaVersion));
        }
        if (current != SchemaVersion) {
            for (const auto sql : MigrationV2)
                if (!execute(QString::fromLatin1(sql), {}, "迁移数据库到版本 2"))
                    return false;
            if (!execute("PRAGMA user_version = 2", {}, "设置数据库版本"))
                return false;
        }
        if (!execute("SELECT s.execution_status, s.execution_result FROM schedules AS s LIMIT 0",
                     {}, "校验定时任务字段"))
            return false;

        // This process holds the database lock. Earlier pending work has no live ACK receiver.
        const auto now = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
        const auto details = QString::fromUtf8(QJsonDocument(QJsonObject{
            {"message", "上次运行已中断，未确认设备是否执行"}
        }).toJson(QJsonDocument::Compact));
        return execute("UPDATE command_records SET status='failed',result_json=?,finished_at=max(created_at,?)"
                       " WHERE status='pending'", {details, now}, "恢复上次未完成的命令") &&
               execute("UPDATE schedules SET execution_status='interrupted',execution_result=?"
                       " WHERE execution_status='running'", {"上次运行已中断，任务未自动重试"}, "恢复上次未完成的任务");
    }();

    if (ready && execute("COMMIT", {}, "提交初始化事务"))
        return true;

    const QString reason = error;
    if (execute("ROLLBACK", {}, "回滚初始化事务"))
        error = reason;
    else
        error = reason + "，" + error;
    return false;
}

bool Database::seed()
{
    const auto now = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    const struct { const char *id; const char *name; } rooms[] = {
        {"A101", "第一多媒体教室"}, {"A102", "第二多媒体教室"}, {"A103", "自习教室"}
    };
    const struct { DeviceType type; const char *code; const char *name; } types[] = {
        {DeviceType::Projector, "PROJ", "投影仪"},
        {DeviceType::Light, "LIGHT", "灯光"},
        {DeviceType::AirConditioner, "AC", "空调"},
        {DeviceType::Curtain, "CURTAIN", "窗帘"},
        {DeviceType::EnvironmentSensor, "ENV", "环境传感器"}
    };

    for (const auto &room : rooms) {
        const auto id = QString::fromLatin1(room.id);
        if (!execute("INSERT INTO classrooms VALUES (?,?,?,?)",
                     {id, QString::fromUtf8(room.name), "A 栋 " + id, now}, "初始化教室"))
            return false;
        for (const auto &device : types) {
            const auto deviceId = id + '-' + QString::fromLatin1(device.code) + "-01";
            if (!execute("INSERT INTO devices(id,classroom_id,name,type) VALUES (?,?,?,?)",
                         {deviceId, id, QString::fromUtf8(device.name), deviceTypeName(device.type)}, "初始化设备"))
                return false;
        }
    }

    const struct {
        const char *id;
        const char *name;
        bool projector;
        int brightness;
        bool airConditioner;
        int position;
    } presets[] = {
        {"class_start", "上课模式", true, 80, true, 50},
        {"class_end", "下课模式", false, 0, false, 100},
        {"multimedia", "多媒体模式", true, 30, true, 0},
        {"self_study", "自习模式", false, 80, true, 100}
    };

    for (const auto &scene : presets) {
        QJsonArray actions;
        const auto append = [&](DeviceType type, const QString &command, const QJsonObject &params) {
            actions.append(QJsonObject{{"device_type", deviceTypeName(type)}, {"command", command}, {"params", params}});
        };
        append(DeviceType::Projector, "set_power", {{"power", scene.projector}});
        append(DeviceType::Light, "set_power", {{"power", scene.brightness > 0}});
        append(DeviceType::Light, "set_brightness", {{"brightness", scene.brightness}});
        append(DeviceType::AirConditioner, "set_power", {{"power", scene.airConditioner}});
        if (scene.airConditioner)
            append(DeviceType::AirConditioner, "set_temperature", {{"temperature", 25}});
        append(DeviceType::Curtain, "set_position", {{"position", scene.position}});
        if (!execute("INSERT INTO scenes VALUES (?,?,?,?,?)",
                     {QString::fromLatin1(scene.id), QString::fromUtf8(scene.name), "预置场景",
                      QString::fromUtf8(QJsonDocument(actions).toJson(QJsonDocument::Compact)), now}, "初始化场景"))
            return false;
    }
    return true;
}

} // namespace classpilot::storage
