#include "database.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPasswordDigestor>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSqlError>
#include <QUuid>

QString Database::uuid() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

Database::Database() : db(QSqlDatabase::addDatabase("QSQLITE", uuid())) {}

Database::~Database()
{
    const QString connection = db.connectionName();
    db.close();
    db = {};
    QSqlDatabase::removeDatabase(connection);
}

bool Database::fail(const QString &text)
{
    message = text;
    return false;
}

bool Database::read(const QString &sql, const QVariantList &values, QSqlQuery &result)
{
    result = QSqlQuery(db);
    if (!result.prepare(sql)) return fail(result.lastError().text());
    for (const auto &value : values) result.addBindValue(value);
    if (!result.exec()) return fail(result.lastError().text());
    return true;
}

bool Database::open(const QString &path)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return fail("无法创建数据库目录：" + QFileInfo(path).absolutePath());
    db.setDatabaseName(path);
    if (!db.open()) return fail(db.lastError().text());
    QSqlQuery q(db);
    if (!q.exec("PRAGMA foreign_keys = ON")) return fail(q.lastError().text());
    if (!db.transaction()) return fail(db.lastError().text());
    if (!initialize()) { db.rollback(); return false; }
    if (!db.commit()) { const auto reason = db.lastError().text(); db.rollback(); return fail(reason); }
    return true;
}

bool Database::initialize()
{
    QSqlQuery q(db);
    if (!q.exec("PRAGMA user_version") || !q.next()) return fail(q.lastError().text());
    const int version = q.value(0).toInt();
    q.finish();
    if (version == 1) return true;
    if (version != 0) return fail("数据库版本不受支持。");
    QFile ddl(":/db/schema.sql");
    if (!ddl.open(QIODevice::ReadOnly)) return fail(ddl.errorString());
    for (const auto &statement : QString::fromUtf8(ddl.readAll()).split(';', Qt::SkipEmptyParts)) {
        if (!statement.trimmed().isEmpty() && !q.exec(statement)) return fail(q.lastError().text());
    }
    if (!signup("演示管理员","admin","123456")) return false;
    if (!q.exec("INSERT INTO Department VALUES ('dept-a','内科'),('dept-b','外科')") ||
        !q.exec("INSERT INTO Doctor VALUES ('doc-a','D001','陈示例','dept-a')"))
        return fail(q.lastError().text());
    if (!read("INSERT INTO Patient VALUES (?,?,?,?,?,?,?,?,?)",
              {uuid(),"000000200101010019","林小样","女","2001-01-01",162,52,"10000000001",
               QDateTime::currentDateTime().toString(Qt::ISODate)},q)) return false;
    if (!q.exec("PRAGMA user_version = 1")) return fail(q.lastError().text());
    return true;
}

static QByteArray digest(const QString &password, const QByteArray &salt)
{
    return QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256,
                                              password.toUtf8(), salt, 120000, 32);
}

bool Database::signup(const QString &fullname, const QString &username, const QString &password)
{
    if (fullname.trimmed().isEmpty() || username.trimmed().isEmpty() ||
        fullname.trimmed().size()>40 || username.trimmed().size()>40 || password.size()<6)
        return fail("请填写姓名和用户名（最多40字），密码至少6位。");
    QByteArray salt(16, Qt::Uninitialized);
    for (char &byte : salt) byte = char(QRandomGenerator::system()->generate() & 0xff);
    QSqlQuery q(db);
    if (read("INSERT INTO User(ID,FULLNAME,USERNAME,SALT,PASSWORD) VALUES(?,?,?,?,?)",
             {uuid(),fullname.trimmed(),username.trimmed(),salt,digest(password,salt)},q)) return true;
    if (message.contains("UNIQUE")) return fail("用户名已存在。");
    return false;
}

bool Database::login(const QString &username, const QString &password)
{
    logout();
    QSqlQuery q(db);
    if (!read("SELECT ID,SALT,PASSWORD FROM User WHERE USERNAME=?", {username.trimmed()},q)) return false;
    if (!q.next() || digest(password,q.value(1).toByteArray()) != q.value(2).toByteArray())
        return fail("用户名或密码错误。");
    userId = q.value(0).toString();
    return true;
}

bool Database::change(const QString &sql, const QVariantList &values, const QString &event)
{
    if (userId.isEmpty()) return fail("请先登录。");
    if (!db.transaction()) return fail(db.lastError().text());
    QSqlQuery q(db);
    if (!read(sql,values,q) || q.numRowsAffected()!=1) {
        if (q.lastError().type()==QSqlError::NoError) message = "记录已变更，请刷新后重试。";
        db.rollback();
        if (message.contains("UNIQUE")) return fail("唯一编号或名称重复，请检查后再保存。");
        if (message.contains("FOREIGN KEY")) return fail("该科室仍有关联医生，请先调整医生所属科室。");
        return false;
    }
    if (!read("INSERT INTO History(USER_ID,EVENT) VALUES(?,?)",{userId,event},q)) {
        db.rollback();
        return false;
    }
    if (!db.commit()) { const auto reason=db.lastError().text(); db.rollback(); return fail(reason); }
    return true;
}

bool Database::patients(const QString &keyword, QSqlQuery &result)
{
    const QString key = keyword.isNull() ? QStringLiteral("") : keyword;
    return read("SELECT ID,NAME,SEX,DOB,AGE,HEIGHT,WEIGHT,MOBILEPHONE,ID_CARD,CREATEDTIMESTAMP "
                "FROM PatientList WHERE instr(NAME,?)>0 OR instr(ID_CARD,?)>0 OR instr(MOBILEPHONE,?)>0 "
                "ORDER BY NAME,ID",{key,key,key},result);
}

bool Database::loadPatient(const QString &id, Patient &p)
{
    QSqlQuery q(db);
    if (!read("SELECT ID,ID_CARD,NAME,SEX,DOB,HEIGHT,WEIGHT,MOBILEPHONE FROM Patient WHERE ID=?",{id},q))
        return false;
    if (!q.next()) return fail("患者记录已不存在。");
    p = {id,q.value(1).toString(),q.value(2).toString(),q.value(3).toString(),
         QDate::fromString(q.value(4).toString(),Qt::ISODate),q.value(5).toDouble(),
         q.value(6).toDouble(),q.value(7).toString()};
    return true;
}

bool Database::savePatient(const Patient &p)
{
    static const QRegularExpression card("^[0-9]{17}[0-9X]$"), phone("^1[0-9]{10}$");
    if (p.name.trimmed().isEmpty() || p.name.trimmed().size()>40) return fail("请填写患者姓名（最多40字）。");
    if (!card.match(p.card).hasMatch()) return fail("身份证须为18位，末位可为 X。");
    if (!phone.match(p.phone).hasMatch()) return fail("手机号须以1开头，共11位。");
    if (!p.birth.isValid() || p.birth>QDate::currentDate()) return fail("请检查出生日期。");
    QVariantList values{p.card,p.name.trimmed(),p.sex,p.birth.toString(Qt::ISODate),p.height,p.weight,p.phone};
    if (p.id.isEmpty()) {
        values << uuid() << QDateTime::currentDateTime().toString(Qt::ISODate);
        return change("INSERT INTO Patient(ID_CARD,NAME,SEX,DOB,HEIGHT,WEIGHT,MOBILEPHONE,ID,CREATEDTIMESTAMP) "
                      "VALUES(?,?,?,?,?,?,?,?,?)", values, "新增患者 " + p.name.trimmed());
    }
    values << p.id;
    return change("UPDATE Patient SET ID_CARD=?,NAME=?,SEX=?,DOB=?,HEIGHT=?,WEIGHT=?,MOBILEPHONE=? WHERE ID=?",
                  values,"修改患者 " + p.name.trimmed());
}

bool Database::deletePatient(const QString &id)
{
    Patient p;
    if (!loadPatient(id,p)) return false;
    return change("DELETE FROM Patient WHERE ID=?",{id},"删除患者 " + p.name);
}
