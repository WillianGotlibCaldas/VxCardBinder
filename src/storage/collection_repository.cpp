#include "storage/collection_repository.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace vx::storage {

CollectionRepository::CollectionRepository(QSqlDatabase db)
    : m_db(std::move(db))
{
}

bool CollectionRepository::setQuantity(const QString &cardId, int variant, int quantity)
{
    QSqlQuery query(m_db);
    if (quantity <= 0) {
        query.prepare(QStringLiteral("DELETE FROM owned_cards WHERE card_id = :card_id AND variant = :variant"));
    } else {
        query.prepare(QStringLiteral(
            "INSERT INTO owned_cards (card_id, variant, quantity) VALUES (:card_id, :variant, :quantity)"
            " ON CONFLICT(card_id, variant) DO UPDATE SET"
            "   quantity = excluded.quantity, updated_at = datetime('now')"));
        query.bindValue(QStringLiteral(":quantity"), quantity);
    }
    query.bindValue(QStringLiteral(":card_id"), cardId);
    query.bindValue(QStringLiteral(":variant"), variant);
    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }
    return true;
}

domain::OwnedQuantities CollectionRepository::loadQuantities() const
{
    domain::OwnedQuantities quantities;
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    if (!query.exec(QStringLiteral("SELECT card_id, variant, quantity FROM owned_cards WHERE quantity > 0"))) {
        m_lastError = query.lastError().text();
        return quantities;
    }
    while (query.next())
        quantities.insert(domain::ownedKey(query.value(0).toString(), query.value(1).toInt()), query.value(2).toInt());
    return quantities;
}

} // namespace vx::storage
