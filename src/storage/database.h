#pragma once

#include <QSqlDatabase>
#include <QString>

namespace vx::storage {

// Conexão SQLite do aplicativo. Abre o arquivo e aplica as migrações pendentes.
// A versão do esquema fica em PRAGMA user_version.
class Database
{
public:
    explicit Database(QString connectionName = QStringLiteral("vx_main"));
    ~Database();

    Database(const Database &) = delete;
    Database &operator=(const Database &) = delete;

    // Use ":memory:" como caminho para um banco temporário (testes).
    bool open(const QString &filePath, QString *error = nullptr);
    void close();

    QSqlDatabase connection() const;
    int schemaVersion() const;

    static int latestSchemaVersion();

private:
    bool migrate(QString *error);

    QString m_connectionName;
};

} // namespace vx::storage
