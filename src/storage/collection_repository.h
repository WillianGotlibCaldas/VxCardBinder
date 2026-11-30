#pragma once

#include "domain/catalog.h"

#include <QSqlDatabase>
#include <QString>

namespace vx::storage {

// Coleção do usuário: quantas cópias tem de cada carta, por acabamento.
class CollectionRepository
{
public:
    explicit CollectionRepository(QSqlDatabase db);

    // Quantidade <= 0 apaga o registro.
    bool setQuantity(const QString &cardId, int variant, int quantity);
    domain::OwnedQuantities loadQuantities() const;

    QString lastError() const { return m_lastError; }

private:
    QSqlDatabase m_db;
    mutable QString m_lastError;
};

} // namespace vx::storage
