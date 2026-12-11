#pragma once

#include <QLockFile>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QVariant>
#include <memory>
#include <optional>

namespace classpilot::storage {

class Repository;

// Owns one named connection. Construct, use and destroy it on the owning thread.
class Database {
public:
    Database() = default;
    ~Database();
    Q_DISABLE_COPY_MOVE(Database)

    static QString defaultPath();
    bool open(const QString &filePath);

    QString filePath() const { return path; }
    QString lastError() const { return error; }

private:
    friend class Repository;

    std::optional<QSqlQuery> execute(const QString &sql, const QVariantList &binds,
                                    const QString &operation);
    bool initialize();
    bool seed();
    bool fail(const QString &operation, const QString &detail);
    void close();

    QSqlDatabase connection;
    std::unique_ptr<QLockFile> owner;
    QString path;
    QString error;
};

} // namespace classpilot::storage
