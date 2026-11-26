#pragma once
#include <QDate>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QVariant>

struct Patient {
    QString id, card, name, sex;
    QDate birth;
    double height = 0, weight = 0;
    QString phone;
};

class Database {
public:
    Database();
    ~Database();
    Q_DISABLE_COPY_MOVE(Database)
    bool open(const QString &path);
    bool login(const QString &username, const QString &password);
    bool signup(const QString &fullname, const QString &username, const QString &password);
    void logout() { userId.clear(); }
    bool patients(const QString &keyword, QSqlQuery &result);
    bool loadPatient(const QString &id, Patient &patient);
    bool savePatient(const Patient &patient);
    bool deletePatient(const QString &id);
    bool read(const QString &sql, const QVariantList &values, QSqlQuery &result);
    bool change(const QString &sql, const QVariantList &values, const QString &event);
    QString error() const { return message; }
    static QString uuid();
private:
    QSqlDatabase db;
    QString userId, message;
    bool fail(const QString &text);
    bool initialize();
};
