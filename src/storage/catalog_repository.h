#pragma once

#include "domain/catalog.h"

#include <QSqlDatabase>
#include <QStringList>

namespace vx::storage {

// Leitura e gravação do catálogo (coleções e cartas). Toda SQL do catálogo fica aqui.
class CatalogRepository
{
public:
    explicit CatalogRepository(QSqlDatabase db);

    // Insere ou atualiza coleções. Não apaga as que sumiram da fonte.
    bool upsertSets(const QList<domain::CardSet> &sets);

    // Insere ou atualiza os dados básicos das cartas de uma coleção.
    // Não apaga raridade e outros detalhes já gravados.
    bool upsertCardStubs(const QList<domain::Card> &cards);

    // Grava os detalhes (raridade, categoria, ilustrador) e marca como carregado.
    bool updateCardDetails(const QList<domain::Card> &cards);

    QList<domain::CardSet> loadSets() const;
    QList<domain::CatalogEntry> loadCatalog() const;
    QStringList cardIdsMissingDetails() const;

    QString lastError() const { return m_lastError; }

private:
    bool fail(const QString &message) const;

    QSqlDatabase m_db;
    mutable QString m_lastError;
};

} // namespace vx::storage
