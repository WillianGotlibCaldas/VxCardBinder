#pragma once

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QSqlDatabase>
#include <QString>

namespace vx::storage {

// Registro de uma imagem da biblioteca (regra R4). O arquivo fica no disco;
// o banco sabe o que existe, onde está e de onde veio.
struct ImageRecord
{
    QString sourceUrl; // URL base, sem qualidade/extensão
    QString quality;   // "low", "high", "logo", "symbol"
    QString ownerType; // "card" ou "set"
    QString language;
    QString ownerId;
    QString filePath;  // relativo à pasta da biblioteca
    qint64 bytes = 0;
    QString status;    // "ok" ou "unavailable"
    QDateTime fetchedAt;
};

class ImageRepository
{
public:
    explicit ImageRepository(QSqlDatabase db);

    bool upsert(const ImageRecord &record);
    QList<ImageRecord> loadAll() const;
    // Imagens de carta já na biblioteca (grade), por pasta da fonte e idioma:
    // "tcgdex/pt-br", "pokemontcg/en", "pocketdb/en"
    QHash<QString, int> countCardImagesBySource() const;

    QString lastError() const { return m_lastError; }

private:
    QSqlDatabase m_db;
    mutable QString m_lastError;
};

} // namespace vx::storage
