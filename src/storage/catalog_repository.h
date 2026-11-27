#pragma once

#include "domain/catalog.h"

#include <QSqlDatabase>
#include <QStringList>

#include <functional>

namespace vx::storage {

// Leitura e gravação do catálogo (coleções e cartas). Toda SQL do catálogo fica aqui.
// Coleções e cartas são identificadas por (idioma, id).
class CatalogRepository
{
public:
    explicit CatalogRepository(QSqlDatabase db);

    // Insere ou atualiza coleções da lista da fonte. Não apaga as que sumiram
    // e não altera o controle de sincronização das cartas.
    bool upsertSets(const QList<domain::CardSet> &sets);

    // Coleções do idioma cuja lista de cartas mudou desde a última sincronização
    // (coleção nova ou total de cartas diferente).
    QStringList setsNeedingCardSync(const QString &language) const;

    // Grava a coleção e suas cartas e marca a coleção como sincronizada.
    // Não apaga raridade e outros detalhes já gravados.
    bool saveSetCards(const domain::CardSet &set, const QList<domain::Card> &cards);

    // Grava a mesma raridade para várias cartas de um idioma.
    bool updateRarity(const QString &language, const QString &rarity, const QStringList &cardIds);

    // Marca todas as cartas do idioma como já consultadas (inclusive as sem raridade).
    bool markRaritiesChecked(const QString &language);

    int countCardsMissingRarity(const QString &language) const;

    QList<domain::CardSet> loadSets() const;
    QList<domain::CatalogEntry> loadCatalog() const;

    QString lastError() const { return m_lastError; }

private:
    bool fail(const QString &message) const;
    bool inTransaction(const std::function<bool()> &work);
    bool upsertSet(const domain::CardSet &set);

    QSqlDatabase m_db;
    mutable QString m_lastError;
};

} // namespace vx::storage
