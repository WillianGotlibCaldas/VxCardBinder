#include "storage/deck_repository.h"

#include "domain/catalog.h"
#include "storage/source_data.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace vx::storage {

namespace {

// Valor em `path` ("legal.standard": um ponto por nível) do objeto
QJsonValue valueAt(const QJsonObject &object, const QString &path)
{
    const QStringList keys = path.split(u'.');
    QJsonValue value = object;
    for (const QString &key : keys) {
        if (!value.isObject())
            return {};
        value = value.toObject().value(key);
    }
    return value;
}

// Campos do JSON de origem (comprimido em source_data), na ordem de `paths`;
// campo ausente fica Undefined. JSON ausente ou inválido: lista vazia.
QJsonArray sourceFields(const QVariant &stored, const QStringList &paths)
{
    const QString json = unpackSourceJson(stored);
    if (json.isEmpty())
        return {};
    const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8());
    if (!document.isObject())
        return {};
    QJsonArray fields;
    for (const QString &path : paths)
        fields.append(valueAt(document.object(), path));
    return fields;
}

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
            "       d.favorite, d.format, d.color1, d.color2, d.cover_manual"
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
        deck.format = domain::deckFormatFromKey(query.value(6).toString());
        deck.coverManual = query.value(9).toBool();
        for (int column : {7, 8}) {
            domain::ElementType color;
            if (domain::elementFromKey(query.value(column).toString(), &color) && !deck.colors.contains(color))
                deck.colors << color;
        }
        decks << deck;
    }
    return decks;
}

bool DeckRepository::setFormat(qint64 deckId, domain::DeckFormat format)
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("UPDATE decks SET format = :format, updated_at = datetime('now') WHERE id = :id"));
    query.bindValue(QStringLiteral(":format"), domain::deckFormatKey(format));
    query.bindValue(QStringLiteral(":id"), deckId);
    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }
    return true;
}

bool DeckRepository::setColors(qint64 deckId, const QList<domain::ElementType> &colors)
{
    auto keyAt = [&colors](int i) {
        return i < colors.size() && i < domain::kMaxDeckColors ? QVariant(domain::elementKey(colors.at(i)))
                                                               : QVariant();
    };
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("UPDATE decks SET color1 = :color1, color2 = :color2 WHERE id = :id"));
    query.bindValue(QStringLiteral(":color1"), keyAt(0));
    query.bindValue(QStringLiteral(":color2"), keyAt(1));
    query.bindValue(QStringLiteral(":id"), deckId);
    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }
    return true;
}

bool DeckRepository::setCover(qint64 deckId, const QString &cardId)
{
    QSqlQuery query(m_db);
    if (cardId.isEmpty()) {
        // Automática: a primeira carta que entrou no deck
        query.prepare(QStringLiteral(
            "UPDATE decks SET cover_manual = 0,"
            " cover_card_id = (SELECT c.card_id FROM deck_cards c WHERE c.deck_id = decks.id"
            "                  ORDER BY c.position, c.card_id LIMIT 1)"
            " WHERE id = :id"));
    } else {
        query.prepare(QStringLiteral("UPDATE decks SET cover_card_id = :cover, cover_manual = 1 WHERE id = :id"));
        query.bindValue(QStringLiteral(":cover"), cardId);
    }
    query.bindValue(QStringLiteral(":id"), deckId);
    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }
    return true;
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
        "INSERT INTO decks (name, cover_card_id, cover_manual, format, color1, color2)"
        " SELECT :name, cover_card_id, cover_manual, format, color1, color2 FROM decks WHERE id = :id"));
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

QList<QStringList> DeckRepository::loadDeckCardIds(qint64 exceptDeckId) const
{
    QList<QStringList> decks;
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    query.prepare(QStringLiteral(
        "SELECT DISTINCT deck_id, card_id FROM deck_cards WHERE deck_id <> :id ORDER BY deck_id"));
    query.bindValue(QStringLiteral(":id"), exceptDeckId);
    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return decks;
    }
    qint64 current = -1;
    while (query.next()) {
        const qint64 deckId = query.value(0).toLongLong();
        if (deckId != current) {
            decks.append(QStringList());
            current = deckId;
        }
        decks.last().append(query.value(1).toString());
    }
    return decks;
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
    QSet<QString> savedIds;
    for (int position = 0; position < keys.size(); ++position) {
        QString cardId;
        int variant = 0;
        if (!splitOwnedKey(keys.at(position), &cardId, &variant))
            continue;
        if (cover.isEmpty())
            cover = cardId;
        savedIds.insert(cardId);
        query.bindValue(QStringLiteral(":deck"), deckId);
        query.bindValue(QStringLiteral(":card"), cardId);
        query.bindValue(QStringLiteral(":variant"), variant);
        query.bindValue(QStringLiteral(":quantity"), cards.value(keys.at(position)));
        query.bindValue(QStringLiteral(":position"), position);
        if (!query.exec())
            return fail(query);
    }

    // Capa escolhida pelo usuário fica enquanto a carta estiver no deck;
    // senão volta a ser automática (a primeira carta)
    bool manual = false;
    query.prepare(QStringLiteral("SELECT cover_card_id, cover_manual FROM decks WHERE id = :id"));
    query.bindValue(QStringLiteral(":id"), deckId);
    if (!query.exec())
        return fail(query);
    if (query.next() && query.value(1).toBool() && savedIds.contains(query.value(0).toString())) {
        cover = query.value(0).toString();
        manual = true;
    }

    query.prepare(QStringLiteral(
        "UPDATE decks SET cover_card_id = :cover, cover_manual = :manual, updated_at = datetime('now')"
        " WHERE id = :id"));
    query.bindValue(QStringLiteral(":cover"), cover.isEmpty() ? QVariant() : QVariant(cover));
    query.bindValue(QStringLiteral(":manual"), manual ? 1 : 0);
    query.bindValue(QStringLiteral(":id"), deckId);
    if (!query.exec())
        return fail(query);

    if (!m_db.commit()) {
        m_lastError = m_db.lastError().text();
        return false;
    }
    return true;
}

namespace {

// Filtro " AND id IN (?, ...)" para a lista de ids; vazio = todas as cartas
QString idFilter(const QStringList *ids)
{
    if (!ids)
        return {};
    QStringList marks;
    marks.fill(QStringLiteral("?"), ids->size());
    return QStringLiteral(" AND id IN (%1)").arg(marks.join(QStringLiteral(", ")));
}

bool execWithIds(QSqlQuery &query, const QString &sql, const QStringList *ids)
{
    if (!query.prepare(sql + idFilter(ids)))
        return false;
    if (ids) {
        for (const QString &id : *ids)
            query.addBindValue(id);
    }
    return query.exec();
}

} // namespace

domain::DeckCardTypes DeckRepository::loadMagicCardTypes(const QStringList *ids) const
{
    domain::DeckCardTypes types;
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    // [type_line, colors, legalities, oracle_text, card_faces, cmc, produced_mana]
    // do JSON da Scryfall. Linhas sem type_line (MTGJSON) são completadas pelos
    // outros idiomas.
    if (!execWithIds(query, QStringLiteral("SELECT id, source_data FROM cards WHERE source_data IS NOT NULL"),
                     ids)) {
        m_lastError = query.lastError().text();
        return types;
    }
    const QStringList paths = {QStringLiteral("type_line"),   QStringLiteral("colors"),
                               QStringLiteral("legalities"),  QStringLiteral("oracle_text"),
                               QStringLiteral("card_faces"),  QStringLiteral("cmc"),
                               QStringLiteral("produced_mana")};
    while (query.next()) {
        const QJsonArray extra = sourceFields(query.value(1), paths);
        if (!extra.at(0).isString())
            continue;
        domain::MagicCardFields fields;
        fields.typeLine = extra.at(0).toString();
        QJsonArray colors = extra.at(1).toArray();
        QString oracle = extra.at(3).toString();
        // Cartas de duas faces: cores e texto ficam nas faces
        for (const QJsonValue &face : extra.at(4).toArray()) {
            const QJsonObject object = face.toObject();
            if (!extra.at(1).isArray()) {
                for (const QJsonValue &color : object.value(QLatin1String("colors")).toArray())
                    colors.append(color);
            }
            if (!extra.at(3).isString())
                oracle += object.value(QLatin1String("oracle_text")).toString() + u'\n';
        }
        for (const QJsonValue &color : std::as_const(colors)) {
            if (!fields.colors.contains(color.toString()))
                fields.colors << color.toString();
        }
        const QJsonObject legalities = extra.at(2).toObject();
        for (auto it = legalities.begin(); it != legalities.end(); ++it)
            fields.legalities.insert(it.key(), it.value().toString());
        fields.oracleText = oracle;
        if (extra.at(5).isDouble())
            fields.manaValue = extra.at(5).toDouble();
        for (const QJsonValue &color : extra.at(6).toArray())
            fields.producedMana << color.toString();
        const domain::DeckCardType type = domain::classifyMagicCard(fields);

        auto it = types.find(query.value(0).toString());
        if (it == types.end())
            types.insert(query.value(0).toString(), type);
        else
            domain::mergeDeckCardType(*it, type); // outro idioma da mesma carta
    }
    return types;
}

domain::DeckCardTypes DeckRepository::loadCardTypes() const
{
    return loadCardTypesFor(nullptr);
}

domain::DeckCardTypes DeckRepository::loadCardTypes(const QStringList &ids) const
{
    if (ids.isEmpty())
        return {};
    return loadCardTypesFor(&ids);
}

domain::DeckCardTypes DeckRepository::loadCardTypesFor(const QStringList *ids) const
{
    if (m_game == domain::Game::Magic)
        return loadMagicCardTypes(ids);
    domain::DeckCardTypes types;
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    // Campos do JSON de origem, nesta ordem:
    // [stage, trainerType, energyType, legal.standard, legal.expanded, types,
    //  evolveFrom, attacks, effect, abilities, hp, retreat, weaknesses,
    //  resistances, suffix, convertedRetreatCost]
    if (!execWithIds(query,
                     QStringLiteral("SELECT id, category, rarity, source_data, name"
                                    " FROM cards WHERE category IS NOT NULL AND category <> ''"),
                     ids)) {
        m_lastError = query.lastError().text();
        return types;
    }
    const QStringList paths = {QStringLiteral("stage"),          QStringLiteral("trainerType"),
                               QStringLiteral("energyType"),     QStringLiteral("legal.standard"),
                               QStringLiteral("legal.expanded"), QStringLiteral("types"),
                               QStringLiteral("evolveFrom"),     QStringLiteral("attacks"),
                               QStringLiteral("effect"),         QStringLiteral("abilities"),
                               QStringLiteral("hp"),             QStringLiteral("retreat"),
                               QStringLiteral("weaknesses"),     QStringLiteral("resistances"),
                               QStringLiteral("suffix"),         QStringLiteral("convertedRetreatCost")};
    // Número que pode vir como texto ("70" na pokemon-tcg-data); -1 = ausente
    auto number = [](const QJsonValue &value) {
        if (value.isDouble())
            return value.toInt();
        if (value.isString()) {
            bool ok = false;
            const int parsed = value.toString().toInt(&ok);
            return ok ? parsed : -1;
        }
        return -1;
    };
    auto typesOf = [](const QJsonValue &list) {
        QStringList out;
        for (const QJsonValue &item : list.toArray())
            out << item.toObject().value(QLatin1String("type")).toString();
        return out;
    };
    auto legal = [](const QJsonValue &value) {
        if (value.isBool())
            return value.toBool() ? 1 : 0;
        if (value.isDouble())
            return value.toInt() != 0 ? 1 : 0;
        return -1;
    };
    while (query.next()) {
        domain::DeckCardFields fields;
        fields.category = query.value(1).toString();
        fields.rarity = query.value(2).toString();
        const QJsonArray extra = sourceFields(query.value(3), paths);
        fields.stage = extra.at(0).toString();
        fields.trainerType = extra.at(1).toString();
        fields.energyType = extra.at(2).toString();
        fields.legalStandard = legal(extra.at(3));
        fields.legalExpanded = legal(extra.at(4));
        for (const QJsonValue &element : extra.at(5).toArray())
            fields.types.append(element.toString());
        fields.name = query.value(4).toString();
        // Análise: linha de evolução, custo dos ataques e textos
        fields.evolveFrom = extra.at(6).toString();
        QString text = extra.at(8).toString();
        for (const QJsonValue &attack : extra.at(7).toArray()) {
            const QJsonObject object = attack.toObject();
            QStringList cost;
            for (const QJsonValue &element : object.value(QLatin1String("cost")).toArray())
                cost << element.toString();
            fields.attackCosts << cost;
            fields.attackNames << object.value(QLatin1String("name")).toString();
            const QJsonValue damage = object.value(QLatin1String("damage"));
            fields.attackDamages << (damage.isDouble() ? QString::number(damage.toInt()) : damage.toString());
            text += u'\n' + object.value(QLatin1String("effect")).toString();
        }
        fields.hp = std::max(number(extra.at(10)), 0);
        fields.retreat = number(extra.at(11));
        if (fields.retreat < 0)
            fields.retreat = number(extra.at(15));
        fields.weaknesses = typesOf(extra.at(12));
        fields.resistances = typesOf(extra.at(13));
        fields.suffix = extra.at(14).toString();
        for (const QJsonValue &ability : extra.at(9).toArray())
            text += u'\n' + ability.toObject().value(QLatin1String("effect")).toString();
        fields.text = text;
        const domain::DeckCardType type = domain::classifyDeckCard(fields);

        auto it = types.find(query.value(0).toString());
        if (it == types.end())
            types.insert(query.value(0).toString(), type);
        else
            domain::mergeDeckCardType(*it, type); // outro idioma da mesma carta
    }
    return types;
}

} // namespace vx::storage
