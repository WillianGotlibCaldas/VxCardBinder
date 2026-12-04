#include "storage/database.h"

#include <QFile>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>

namespace vx::storage {

namespace {

// Migrações em ordem. A posição + 1 é a versão do esquema.
const QStringList kMigrations = {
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

} // namespace

Database::Database(QString connectionName)
    : m_connectionName(std::move(connectionName))
{
}

Database::~Database()
{
    close();
}

bool Database::open(const QString &filePath, QString *error)
{
    close();

    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    db.setDatabaseName(filePath);
    if (!db.open()) {
        setError(error, QStringLiteral("Não foi possível abrir o banco: %1").arg(db.lastError().text()));
        return false;
    }

    {
        // Escopo próprio: um comando ainda aberto impediria o commit da migração.
        QSqlQuery query(db);
        query.exec(QStringLiteral("PRAGMA journal_mode = WAL"));
        // Com WAL, NORMAL não arrisca a base (só a última transação numa queda
        // de energia) e evita um fsync por commit: gravações bem mais rápidas
        query.exec(QStringLiteral("PRAGMA synchronous = NORMAL"));
        // Ordenações e tabelas temporárias da leitura do catálogo em memória;
        // cache de páginas maior (64 MB) para bases de centenas de MB
        query.exec(QStringLiteral("PRAGMA temp_store = MEMORY"));
        query.exec(QStringLiteral("PRAGMA cache_size = -65536"));
        // Outro processo (o atualizador) gravando: espera em vez de falhar
        query.exec(QStringLiteral("PRAGMA busy_timeout = 10000"));
        query.finish();
    }

    // Migrações que recriam tabelas exigem chaves estrangeiras desligadas
    // (só tem efeito fora de transação). A integridade é conferida no fim.
    QSqlQuery(db).exec(QStringLiteral("PRAGMA foreign_keys = OFF"));
    const int versionBefore = schemaVersion();
    const bool migrated = migrate(error);
    QSqlQuery(db).exec(QStringLiteral("PRAGMA foreign_keys = ON"));
    if (!migrated)
        return false;
    // Com as chaves ligadas nenhuma gravação quebra referências; só uma
    // migração (chaves desligadas) pode. A conferência varre a base inteira
    // (centenas de ms nas grandes): só depois de migrar.
    if (schemaVersion() == versionBefore)
        return true;

    QSqlQuery check(db);
    if (check.exec(QStringLiteral("PRAGMA foreign_key_check")) && check.next()) {
        setError(error, QStringLiteral("Banco com referências inválidas na tabela %1.").arg(check.value(0).toString()));
        return false;
    }
    return true;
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
    QSqlQuery query(connection());
    if (query.exec(QStringLiteral("PRAGMA user_version")) && query.next())
        return query.value(0).toInt();
    return -1;
}

int Database::latestSchemaVersion()
{
    return static_cast<int>(kMigrations.size());
}

bool Database::migrate(QString *error)
{
    QSqlDatabase db = connection();
    const int current = schemaVersion();
    if (current < 0) {
        setError(error, QStringLiteral("Não foi possível ler a versão do esquema."));
        return false;
    }
    if (current > latestSchemaVersion()) {
        setError(error, QStringLiteral("O banco é de uma versão mais nova do programa (esquema %1).").arg(current));
        return false;
    }

    for (int version = current + 1; version <= latestSchemaVersion(); ++version) {
        QFile file(kMigrations.at(version - 1));
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            setError(error, QStringLiteral("Migração não encontrada: %1").arg(file.fileName()));
            return false;
        }
        const QString script = QString::fromUtf8(file.readAll());

        db.transaction();
        QSqlQuery query(db);
        for (const QString &statement : splitStatements(script)) {
            if (!query.exec(statement)) {
                const QString message = QStringLiteral("Falha na migração %1: %2")
                                            .arg(version)
                                            .arg(query.lastError().text());
                db.rollback();
                setError(error, message);
                return false;
            }
        }
        // PRAGMA não aceita parâmetro; a versão é um inteiro nosso.
        query.exec(QStringLiteral("PRAGMA user_version = %1").arg(version));
        query.finish();
        if (!db.commit()) {
            setError(error, QStringLiteral("Falha ao gravar a migração %1: %2").arg(version).arg(db.lastError().text()));
            return false;
        }
    }
    return true;
}

} // namespace vx::storage
