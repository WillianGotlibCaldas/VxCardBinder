#include "storage/deck_repository.h"

#include "domain/catalog.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace vx::storage {

namespace {

// "sv01-001#2" -> ("sv01-001", 2)
bool splitOwnedKey(const QString &key, QString *cardId, int *variant)
{
    const qsizetype hash = key.lastIndexOf(u'#');
    if (hash <= 0)
        return false;
    bool ok = false;
    *variant = key.mid(hash + 1).toInt(&ok);
    *cardId = key.left(hash);
    return ok;
}

} // namespace

DeckRepository::DeckRepository(QSqlDatabase db)
    : m_db(std::move(db))
{
}

QList<domain::DeckSummary> DeckRepository::listDecks() const
{
    QList<domain::DeckSummary> decks;
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    if (!query.exec(QStringLiteral(
            "SELECT d.id, d.name, d.cover_card_id, d.updated_at,"
            "       COALESCE((SELECT SUM(c.quantity) FROM deck_cards c WHERE c.deck_id = d.id), 0),"
            "       d.favorite"
            " FROM decks d ORDER BY d.favorite DESC, d.updated_at DESC, d.id DESC"))) {
        m_lastError = query.lastError().text();
        return decks;
    }
    while (query.next()) {
        domain::DeckSummary deck;
        deck.id = query.value(0).toLongLong();
        deck.name = query.value(1).toString();
        deck.coverCardId = query.value(2).toString();
        deck.updatedAt = query.value(3).toString();
        deck.cardCount = query.value(4).toInt();
        deck.favorite = query.value(5).toBool();
        decks << deck;
    }
    return decks;
}

bool DeckRepository::setFavorite(qint64 deckId, bool favorite)
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("UPDATE decks SET favorite = :favorite WHERE id = :id"));
    query.bindValue(QStringLiteral(":favorite"), favorite ? 1 : 0);
    query.bindValue(QStringLiteral(":id"), deckId);
    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }
    return true;
}

qint64 DeckRepository::duplicateDeck(qint64 deckId, const QString &name)
{
    if (!m_db.transaction()) {
        m_lastError = m_db.lastError().text();
        return 0;
    }
    auto fail = [this](const QSqlQuery &query) {
        m_lastError = query.lastError().text();
        m_db.rollback();
        return qint64(0);
    };

    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "INSERT INTO decks (name, cover_card_id) SELECT :name, cover_card_id FROM decks WHERE id = :id"));
    query.bindValue(QStringLiteral(":name"), name);
    query.bindValue(QStringLiteral(":id"), deckId);
    if (!query.exec())
        return fail(query);
    if (query.numRowsAffected() != 1) {
        m_lastError = QStringLiteral("deck %1 não existe").arg(deckId);
        m_db.rollback();
        return 0;
    }
    const qint64 copyId = query.lastInsertId().toLongLong();

    query.prepare(QStringLiteral(
        "INSERT INTO deck_cards (deck_id, card_id, variant, quantity, position)"
        " SELECT :copy, card_id, variant, quantity, position FROM deck_cards WHERE deck_id = :id"));
    query.bindValue(QStringLiteral(":copy"), copyId);
    query.bindValue(QStringLiteral(":id"), deckId);
    if (!query.exec())
        return fail(query);

    if (!m_db.commit()) {
        m_lastError = m_db.lastError().text();
        return 0;
    }
    return copyId;
}

qint64 DeckRepository::createDeck(const QString &name)
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("INSERT INTO decks (name) VALUES (:name)"));
    query.bindValue(QStringLiteral(":name"), name);
    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return 0;
    }
    return query.lastInsertId().toLongLong();
}

bool DeckRepository::renameDeck(qint64 deckId, const QString &name)
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("UPDATE decks SET name = :name, updated_at = datetime('now') WHERE id = :id"));
    query.bindValue(QStringLiteral(":name"), name);
    query.bindValue(QStringLiteral(":id"), deckId);
    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }
    return true;
}

bool DeckRepository::deleteDeck(qint64 deckId)
{
    if (!m_db.transaction()) {
        m_lastError = m_db.lastError().text();
        return false;
    }
    QSqlQuery query(m_db);
    // Apaga as cartas mesmo se as chaves estrangeiras estiverem desligadas
    for (const QString &sql : {QStringLiteral("DELETE FROM deck_cards WHERE deck_id = :id"),
                               QStringLiteral("DELETE FROM decks WHERE id = :id")}) {
        query.prepare(sql);
        query.bindValue(QStringLiteral(":id"), deckId);
        if (!query.exec()) {
            m_lastError = query.lastError().text();
            m_db.rollback();
            return false;
        }
    }
    return m_db.commit();
}

domain::DeckQuantities DeckRepository::loadCards(qint64 deckId, QStringList *order) const
{
    domain::DeckQuantities cards;
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    query.prepare(QStringLiteral(
        "SELECT card_id, variant, quantity FROM deck_cards WHERE deck_id = :id ORDER BY position, card_id"));
    query.bindValue(QStringLiteral(":id"), deckId);
    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return cards;
    }
    while (query.next()) {
        const QString key = domain::ownedKey(query.value(0).toString(), query.value(1).toInt());
        cards.insert(key, query.value(2).toInt());
        if (order)
            order->append(key);
    }
    return cards;
}

bool DeckRepository::saveCards(qint64 deckId, const domain::DeckQuantities &cards, const QStringList &order)
{
    if (!m_db.transaction()) {
        m_lastError = m_db.lastError().text();
        return false;
    }
    auto fail = [this](const QSqlQuery &query) {
        m_lastError = query.lastError().text();
        m_db.rollback();
        return false;
    };

    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("DELETE FROM deck_cards WHERE deck_id = :id"));
    query.bindValue(QStringLiteral(":id"), deckId);
    if (!query.exec())
        return fail(query);

    // Cartas fora de `order` vão para o fim, na ordem do hash
    QStringList keys;
    for (const QString &key : order) {
        if (cards.value(key) > 0 && !keys.contains(key))
            keys << key;
    }
    for (auto it = cards.cbegin(); it != cards.cend(); ++it) {
        if (it.value() > 0 && !keys.contains(it.key()))
            keys << it.key();
    }

    query.prepare(QStringLiteral(
        "INSERT INTO deck_cards (deck_id, card_id, variant, quantity, position)"
        " VALUES (:deck, :card, :variant, :quantity, :position)"));
    QString cover;
    for (int position = 0; position < keys.size(); ++position) {
        QString cardId;
        int variant = 0;
        if (!splitOwnedKey(keys.at(position), &cardId, &variant))
            continue;
        if (cover.isEmpty())
            cover = cardId;
        query.bindValue(QStringLiteral(":deck"), deckId);
        query.bindValue(QStringLiteral(":card"), cardId);
        query.bindValue(QStringLiteral(":variant"), variant);
        query.bindValue(QStringLiteral(":quantity"), cards.value(keys.at(position)));
        query.bindValue(QStringLiteral(":position"), position);
        if (!query.exec())
            return fail(query);
    }

    query.prepare(QStringLiteral(
        "UPDATE decks SET cover_card_id = :cover, updated_at = datetime('now') WHERE id = :id"));
    query.bindValue(QStringLiteral(":cover"), cover.isEmpty() ? QVariant() : QVariant(cover));
    query.bindValue(QStringLiteral(":id"), deckId);
    if (!query.exec())
        return fail(query);

    if (!m_db.commit()) {
        m_lastError = m_db.lastError().text();
        return false;
    }
    return true;
}

domain::DeckCardTypes DeckRepository::loadCardTypes() const
{
    domain::DeckCardTypes types;
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    // O JSON só é lido nas cartas que precisam dele (Treinador e Energia)
    if (!query.exec(QStringLiteral(
            "SELECT id, category, rarity,"
            "       CASE WHEN category IN ('Trainer', 'Treinador') AND json_valid(source_json)"
            "            THEN json_extract(source_json, '$.trainerType') END,"
            "       CASE WHEN category IN ('Energy', 'Energia') AND json_valid(source_json)"
            "            THEN json_extract(source_json, '$.energyType') END"
            " FROM cards WHERE category IS NOT NULL AND category <> ''"))) {
        m_lastError = query.lastError().text();
        return types;
    }
    while (query.next()) {
        const domain::DeckCardType type =
            domain::classifyDeckCard(query.value(1).toString(), query.value(3).toString(),
                                     query.value(4).toString(), query.value(2).toString());
        auto it = types.find(query.value(0).toString());
        if (it == types.end()) {
            types.insert(query.value(0).toString(), type);
            continue;
        }
        // Outro idioma da mesma carta: completa o que faltava
        if (it->kind == domain::DeckCardKind::Unknown)
            it->kind = type.kind;
        it->stadium = it->stadium || type.stadium;
        it->aceSpec = it->aceSpec || type.aceSpec;
        it->basicEnergy = it->basicEnergy || type.basicEnergy;
    }
    return types;
}

} // namespace vx::storage
