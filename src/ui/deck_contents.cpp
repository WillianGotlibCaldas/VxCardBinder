#include "ui/deck_contents.h"

#include "domain/catalog.h"

#include <QCoreApplication>

namespace vx::ui {

namespace {

// "sv01-001#2" -> "sv01-001"
QString cardIdOf(const QString &key)
{
    const qsizetype hash = key.lastIndexOf(u'#');
    return hash < 0 ? key : key.left(hash);
}

} // namespace

DeckContents::DeckContents(QObject *parent)
    : QObject(parent)
{
}

void DeckContents::setCardTypes(domain::DeckCardTypes types)
{
    m_types = std::move(types);
    emit changed();
}

domain::DeckCardType DeckContents::cardType(const QString &cardId) const
{
    return m_types.value(cardId);
}

void DeckContents::reset(const domain::DeckQuantities &cards, const QStringList &order,
                         const QHash<QString, QString> &names)
{
    m_cards.clear();
    m_order.clear();
    m_names.clear();
    for (const QString &key : order) {
        if (cards.value(key) > 0 && !m_cards.contains(key)) {
            m_cards.insert(key, cards.value(key));
            m_order << key;
        }
    }
    for (auto it = cards.cbegin(); it != cards.cend(); ++it) {
        if (it.value() > 0 && !m_cards.contains(it.key())) {
            m_cards.insert(it.key(), it.value());
            m_order << it.key();
        }
    }
    for (const QString &key : std::as_const(m_order))
        m_names.insert(key, names.value(key));
    emit changed();
}

int DeckContents::quantity(const QString &cardId, int variant) const
{
    return m_cards.value(domain::ownedKey(cardId, variant));
}

int DeckContents::copiesOfName(const QString &name) const
{
    int copies = 0;
    for (auto it = m_cards.cbegin(); it != m_cards.cend(); ++it) {
        if (m_names.value(it.key()).compare(name, Qt::CaseInsensitive) == 0)
            copies += it.value();
    }
    return copies;
}

int DeckContents::position(const QString &cardId, int variant) const
{
    return static_cast<int>(m_order.indexOf(domain::ownedKey(cardId, variant)));
}

domain::DeckStats DeckContents::stats() const
{
    domain::DeckStats stats;
    for (auto it = m_cards.cbegin(); it != m_cards.cend(); ++it)
        stats.add(m_types.value(cardIdOf(it.key())), it.value(), m_format);
    return stats;
}

void DeckContents::setFormat(domain::DeckFormat format)
{
    if (format == m_format)
        return;
    m_format = format;
    emit changed();
}

void DeckContents::setGame(domain::Game game)
{
    if (game == m_game)
        return;
    m_game = game;
    emit changed();
}

domain::DeckAddCheck DeckContents::checkAdd(const QString &cardId, const QString &name, int available) const
{
    return domain::checkDeckAdd(stats(), m_types.value(cardId), copiesOfName(name), available, rules());
}

domain::DeckAddCheck DeckContents::add(const QString &cardId, int variant, const QString &name, int available)
{
    const domain::DeckAddCheck check = checkAdd(cardId, name, available);
    if (check != domain::DeckAddCheck::Ok)
        return check;
    const QString key = domain::ownedKey(cardId, variant);
    if (!m_cards.contains(key)) {
        m_order << key;
        m_names.insert(key, name);
    }
    ++m_cards[key];
    emit changed();
    return check;
}

bool DeckContents::remove(const QString &cardId, int variant)
{
    const QString key = domain::ownedKey(cardId, variant);
    auto it = m_cards.find(key);
    if (it == m_cards.end())
        return false;
    if (--it.value() <= 0) {
        m_cards.erase(it);
        m_order.removeOne(key);
        m_names.remove(key);
    }
    emit changed();
    return true;
}

QString deckAddCheckMessage(domain::DeckAddCheck check, const QString &cardName, const domain::DeckRules &rules)
{
    switch (check) {
    case domain::DeckAddCheck::Ok:
        break;
    case domain::DeckAddCheck::DeckFull:
        return QCoreApplication::translate("DeckContents", "O deck já tem %1 cartas.").arg(rules.deckSize);
    case domain::DeckAddCheck::CopyLimit:
        if (rules.maxCopies == 1)
            return QCoreApplication::translate("DeckContents", "Só pode haver uma cópia de \"%1\" neste formato.")
                .arg(cardName);
        return QCoreApplication::translate("DeckContents", "Máximo de %1 cópias de \"%2\".")
            .arg(rules.maxCopies)
            .arg(cardName);
    case domain::DeckAddCheck::AceSpecLimit:
        return QCoreApplication::translate("DeckContents", "Só pode haver %1 carta ACE SPEC no deck.")
            .arg(domain::kMaxAceSpec);
    case domain::DeckAddCheck::RadiantLimit:
        return QCoreApplication::translate("DeckContents", "Só pode haver %1 Pokémon Radiante no deck.")
            .arg(domain::kMaxRadiant);
    case domain::DeckAddCheck::NoCopiesLeft:
        return QCoreApplication::translate("DeckContents", "Todas as cópias de \"%1\" da sua coleção já estão no deck.")
            .arg(cardName);
    }
    return {};
}

} // namespace vx::ui
