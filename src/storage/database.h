#pragma once

#include <QSqlDatabase>
#include <QString>

namespace vx::storage {

// Conexão SQLite de uma biblioteca. Dois arquivos:
//   - catálogo (catalog.db): arquivo principal; pode ser trocado inteiro pela
//     semente do instalador;
//   - dados do usuário (user.db): coleção e decks, anexado como "userdata".
// Os nomes das tabelas não se repetem entre os dois: as consultas usam os
// nomes sem prefixo. Cada arquivo tem a própria versão de esquema, em
// PRAGMA user_version, e as próprias migrações.
class Database
{
public:
    explicit Database(QString connectionName = QStringLiteral("vx_main"));
    ~Database();

    Database(const Database &) = delete;
    Database &operator=(const Database &) = delete;

    // Abre (e cria, se faltar) os dois arquivos e aplica as migrações pendentes.
    bool open(const QString &catalogPath, const QString &userPath, QString *error = nullptr);
    // Catálogo e dados do usuário em memória (testes).
    bool openInMemory(QString *error = nullptr);
    void close();

    QSqlDatabase connection() const;
    int schemaVersion() const;     // catálogo
    int userSchemaVersion() const; // dados do usuário

    static int latestSchemaVersion();
    static int latestUserSchemaVersion();

    // collection.db da versão 1.1.0 e anteriores (catálogo e usuário num
    // arquivo só): aplica as migrações antigas pendentes (001 a 016). Usado
    // só para separar o arquivo antigo (storage/library_files.h).
    static bool migrateLegacy(const QString &filePath, QString *error = nullptr);
    static int latestLegacySchemaVersion();

private:
    QString m_connectionName;
};

} // namespace vx::storage
