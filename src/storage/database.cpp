#include "storage/database.h"

#include <QAtomicInt>
#include <QFile>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>

namespace vx::storage {

namespace {

// Nome do arquivo de dados do usuário anexado ao catálogo
const QString kUserSchema = QStringLiteral("userdata");

// Migrações de cada arquivo, em ordem. A posição + 1 é a versão do esquema.
const QStringList kCatalogMigrations = {
    QStringLiteral(":/vx/storage/migrations/catalog/001_catalogo.sql"),
};

// Comandos com o prefixo "userdata." (o arquivo está anexado)
const QStringList kUserMigrations = {
    QStringLiteral(":/vx/storage/migrations/user/001_usuario.sql"),
    QStringLiteral(":/vx/storage/migrations/user/002_capa_do_deck.sql"),
};

// collection.db das versões até a 1.1.0 (catálogo e usuário juntos)
const QStringList kLegacyMigrations = {
    QStringLiteral(":/vx/storage/migrations/001_inicial.sql"),
    QStringLiteral(":/vx/storage/migrations/002_idioma.sql"),
    QStringLiteral(":/vx/storage/migrations/003_indices_por_id.sql"),
    QStringLiteral(":/vx/storage/migrations/004_dados_completos.sql"),
    QStringLiteral(":/vx/storage/migrations/005_reavaliar_imagens_de_colecao.sql"),
    QStringLiteral(":/vx/storage/migrations/006_colecao_do_usuario.sql"),
    QStringLiteral(":/vx/storage/migrations/007_imagens_do_pacote_pocket.sql"),
    QStringLiteral(":/vx/storage/migrations/008_imagens_de_outras_fontes.sql"),
    QStringLiteral(":/vx/storage/migrations/009_numeracao_oficial_pocket.sql"),
    QStringLiteral(":/vx/storage/migrations/010_simbolos_de_outras_fontes.sql"),
    QStringLiteral(":/vx/storage/migrations/011_decks.sql"),
    QStringLiteral(":/vx/storage/migrations/012_deck_favorito.sql"),
    QStringLiteral(":/vx/storage/migrations/013_formato_do_deck.sql"),
    QStringLiteral(":/vx/storage/migrations/014_cores_do_deck.sql"),
    QStringLiteral(":/vx/storage/migrations/015_variantes_calculadas.sql"),
    QStringLiteral(":/vx/storage/migrations/016_indice_variantes.sql"),
};

void setError(QString *error, const QString &message)
{
    if (error)
        *error = message;
}

// Divide o script em comandos. Basta para nossas migrações: o corpo de um
// CREATE TRIGGER (BEGIN ... END) fica inteiro num comando só.
QStringList splitStatements(const QString &script)
{
    QStringList lines;
    for (const QString &line : script.split(u'\n')) {
        if (!line.trimmed().startsWith(QStringLiteral("--")))
            lines << line;
    }

    QStringList statements;
    QString trigger;
    for (const QString &part : lines.join(u'\n').split(u';')) {
        const QString statement = part.trimmed();
        if (statement.isEmpty())
            continue;
        if (!trigger.isEmpty() || statement.startsWith(QStringLiteral("CREATE TRIGGER"), Qt::CaseInsensitive)) {
            trigger += statement + u';';
            if (statement.endsWith(QStringLiteral("END"), Qt::CaseInsensitive)) {
                trigger.chop(1);
                statements << trigger;
                trigger.clear();
            }
            continue;
        }
        statements << statement;
    }
    return statements;
}

int schemaVersionOf(const QSqlDatabase &db, const QString &schema)
{
    QSqlQuery query(db);
    if (query.exec(QStringLiteral("PRAGMA %1.user_version").arg(schema)) && query.next())
        return query.value(0).toInt();
    return -1;
}

// Pragmas de cada arquivo aberto (principal ou anexado)
void configureSchema(const QSqlDatabase &db, const QString &schema)
{
    QSqlQuery query(db);
    query.exec(QStringLiteral("PRAGMA %1.journal_mode = WAL").arg(schema));
    // Com WAL, NORMAL não arrisca a base (só a última transação numa queda
    // de energia) e evita um fsync por commit: gravações bem mais rápidas
    query.exec(QStringLiteral("PRAGMA %1.synchronous = NORMAL").arg(schema));
    query.finish();
}

// Aplica as migrações pendentes de `schema` ("main" ou o arquivo anexado)
bool migrate(QSqlDatabase db, const QString &schema, const QStringList &migrations, const QString &label,
             QString *error)
{
    const int current = schemaVersionOf(db, schema);
    if (current < 0) {
        setError(error, QStringLiteral("Não foi possível ler a versão do esquema (%1).").arg(label));
        return false;
    }
    if (current > migrations.size()) {
        setError(error, QStringLiteral("O arquivo %1 é de uma versão mais nova do programa (esquema %2).")
                            .arg(label)
                            .arg(current));
        return false;
    }

    for (int version = current + 1; version <= migrations.size(); ++version) {
        QFile file(migrations.at(version - 1));
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            setError(error, QStringLiteral("Migração não encontrada: %1").arg(file.fileName()));
            return false;
        }
        const QString script = QString::fromUtf8(file.readAll());

        db.transaction();
        QSqlQuery query(db);
        for (const QString &statement : splitStatements(script)) {
            if (!query.exec(statement)) {
                const QString message = QStringLiteral("Falha na migração %1 de %2: %3")
                                            .arg(version)
                                            .arg(label, query.lastError().text());
                db.rollback();
                setError(error, message);
                return false;
            }
        }
        // PRAGMA não aceita parâmetro; a versão é um inteiro nosso.
        query.exec(QStringLiteral("PRAGMA %1.user_version = %2").arg(schema).arg(version));
        query.finish();
        if (!db.commit()) {
            setError(error, QStringLiteral("Falha ao gravar a migração %1 de %2: %3")
                                .arg(version)
                                .arg(label, db.lastError().text()));
            return false;
        }
    }
    return true;
}

// Migrações que recriam tabelas exigem chaves estrangeiras desligadas (só tem
// efeito fora de transação). Com as chaves ligadas nenhuma gravação quebra
// referências; só uma migração pode, então a conferência (que varre a base
// inteira) só roda quando houve migração.
bool migrateChecked(QSqlDatabase db, const QString &schema, const QStringList &migrations, const QString &label,
                    QString *error)
{
    const int before = schemaVersionOf(db, schema);
    QSqlQuery(db).exec(QStringLiteral("PRAGMA foreign_keys = OFF"));
    const bool migrated = migrate(db, schema, migrations, label, error);
    QSqlQuery(db).exec(QStringLiteral("PRAGMA foreign_keys = ON"));
    if (!migrated)
        return false;
    if (schemaVersionOf(db, schema) == before)
        return true;

    QSqlQuery check(db);
    if (check.exec(QStringLiteral("PRAGMA %1.foreign_key_check").arg(schema)) && check.next()) {
        setError(error, QStringLiteral("Arquivo %1 com referências inválidas na tabela %2.")
                            .arg(label, check.value(0).toString()));
        return false;
    }
    return true;
}

} // namespace

Database::Database(QString connectionName)
    : m_connectionName(std::move(connectionName))
{
}

Database::~Database()
{
    close();
}

bool Database::open(const QString &catalogPath, const QString &userPath, QString *error)
{
    close();

    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    db.setDatabaseName(catalogPath);
    if (!db.open()) {
        setError(error, QStringLiteral("Não foi possível abrir o catálogo: %1").arg(db.lastError().text()));
        return false;
    }

    {
        // Escopo próprio: um comando ainda aberto impediria o commit da migração.
        QSqlQuery query(db);
        // Ordenações e tabelas temporárias da leitura do catálogo em memória;
        // cache de páginas maior (64 MB) para catálogos de centenas de MB
        query.exec(QStringLiteral("PRAGMA temp_store = MEMORY"));
        query.exec(QStringLiteral("PRAGMA cache_size = -65536"));
        // Outro processo (o atualizador) gravando: espera em vez de falhar
        query.exec(QStringLiteral("PRAGMA busy_timeout = 10000"));
        query.finish();
    }
    configureSchema(db, QStringLiteral("main"));

    {
        QSqlQuery attach(db);
        attach.prepare(QStringLiteral("ATTACH DATABASE ? AS ") + kUserSchema);
        attach.addBindValue(userPath);
        if (!attach.exec()) {
            setError(error, QStringLiteral("Não foi possível abrir os dados do usuário: %1")
                                .arg(attach.lastError().text()));
            return false;
        }
    }
    configureSchema(db, kUserSchema);

    return migrateChecked(db, QStringLiteral("main"), kCatalogMigrations, QStringLiteral("catalog.db"), error)
        && migrateChecked(db, kUserSchema, kUserMigrations, QStringLiteral("user.db"), error);
}

bool Database::openInMemory(QString *error)
{
    return open(QStringLiteral(":memory:"), QStringLiteral(":memory:"), error);
}

void Database::close()
{
    if (!QSqlDatabase::contains(m_connectionName))
        return;
    {
        QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
        db.close();
    }
    QSqlDatabase::removeDatabase(m_connectionName);
}

QSqlDatabase Database::connection() const
{
    return QSqlDatabase::database(m_connectionName, false);
}

int Database::schemaVersion() const
{
    return schemaVersionOf(connection(), QStringLiteral("main"));
}

int Database::userSchemaVersion() const
{
    return schemaVersionOf(connection(), kUserSchema);
}

int Database::latestSchemaVersion()
{
    return static_cast<int>(kCatalogMigrations.size());
}

int Database::latestUserSchemaVersion()
{
    return static_cast<int>(kUserMigrations.size());
}

int Database::latestLegacySchemaVersion()
{
    return static_cast<int>(kLegacyMigrations.size());
}

bool Database::migrateLegacy(const QString &filePath, QString *error)
{
    static QAtomicInt counter;
    const QString name = QStringLiteral("vx_legacy_%1").arg(counter.fetchAndAddRelaxed(1));
    bool ok = false;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
        db.setDatabaseName(filePath);
        if (!db.open()) {
            setError(error, QStringLiteral("Não foi possível abrir %1: %2").arg(filePath, db.lastError().text()));
        } else {
            QSqlQuery(db).exec(QStringLiteral("PRAGMA busy_timeout = 10000"));
            ok = migrateChecked(db, QStringLiteral("main"), kLegacyMigrations, QStringLiteral("collection.db"), error);
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(name);
    return ok;
}

} // namespace vx::storage
