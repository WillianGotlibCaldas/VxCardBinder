#include "services/magic_catalog_sync.h"

#include "catalog_sources/scryfall_client.h"
#include "storage/catalog_repository.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>

namespace vx::services {

namespace {

const QString kSource = QStringLiteral("scryfall");
const QString kDefaultLanguage = QStringLiteral("en");
const QString kPortuguese = QStringLiteral("pt");
const QString kSweepEndpoint = QStringLiteral("sweep");
constexpr int kMaxRetries = 6;
constexpr int kRetryDelayMs = 10'000;
// Recarregar o catálogo inteiro (dezenas de milhares de cartas) é caro
constexpr int kNotifyEveryMs = 15'000;

} // namespace

MagicCatalogSync::MagicCatalogSync(catalog_sources::ScryfallClient *client, storage::CatalogRepository *repository,
                                   QObject *parent)
    : QObject(parent)
    , m_client(client)
    , m_repository(repository)
{
}

void MagicCatalogSync::start()
{
    if (m_running)
        return;
    m_running = true;
    m_failures = 0;
    m_retries = 0;
    m_cardsSaved = 0;
    m_setsDone = 0;
    m_sinceNotify.start();
    emit statusChanged(tr("Magic: buscando a lista de coleções na Scryfall..."));
    m_client->fetchSets([this](const QList<domain::CardSet> &sets, const QString &error) { onSets(sets, error); });
}

void MagicCatalogSync::onSets(const QList<domain::CardSet> &sets, const QString &error)
{
    if (!error.isEmpty()) {
        if (catalog_sources::ScryfallClient::isThrottled(error) && m_retries < kMaxRetries) {
            retryLater([this] {
                m_client->fetchSets(
                    [this](const QList<domain::CardSet> &again, const QString &e) { onSets(again, e); });
            });
            return;
        }
        emit statusChanged(tr("Magic: não foi possível buscar as coleções: %1").arg(error));
        finish(false);
        return;
    }
    if (!m_repository->upsertSets(sets)) {
        emit statusChanged(tr("Magic: erro ao gravar as coleções: %1").arg(m_repository->lastError()));
        finish(false);
        return;
    }
    m_sets.clear();
    for (const domain::CardSet &set : sets)
        m_sets.insert(set.id, set);

    m_pending.clear();
    for (const QString &id : m_repository->setsNeedingCardSync(kDefaultLanguage)) {
        if (m_sets.contains(id))
            m_pending << id;
    }
    m_setsTotal = int(m_pending.size());
    // Coleções que já tinham cartas: as novas também buscam o português por coleção
    m_knownSets.clear();
    const QHash<QString, int> counts = m_repository->cardCountsBySet(kDefaultLanguage);
    for (auto it = counts.cbegin(); it != counts.cend(); ++it)
        m_knownSets.insert(it.key());

    // Português primeiro (regra R1): uma varredura (~2 min) cobre todas as coleções
    m_sweptThisRun = portugueseSweepDue();
    if (m_sweptThisRun)
        startPortugueseSweep();
    else
        nextSet();
}

void MagicCatalogSync::nextSet()
{
    if (m_pending.isEmpty()) {
        notifyChanged(true);
        finish(m_failures == 0);
        return;
    }
    m_currentSet = m_pending.takeFirst();
    m_currentCards.clear();
    emit statusChanged(tr("Magic: coleção %1 de %2 (%3)")
                           .arg(m_setsDone + 1)
                           .arg(m_setsTotal)
                           .arg(m_sets.value(m_currentSet).name));
    requestSetCards(kDefaultLanguage);
}

void MagicCatalogSync::requestSetCards(const QString &language)
{
    m_currentLanguage = language;
    m_currentCards.clear();
    // Impressão padrão: sem filtro de idioma; português: lang:pt
    m_client->fetchSetCards(m_currentSet, language == kDefaultLanguage ? QString() : language, 0,
                            [this](const QList<domain::Card> &cards, const QString &next, const QString &error) {
                                onSetPage(cards, next, error);
                            });
}

void MagicCatalogSync::onSetPage(const QList<domain::Card> &cards, const QString &nextPage, const QString &error)
{
    if (!error.isEmpty()) {
        if (catalog_sources::ScryfallClient::isThrottled(error) && m_retries < kMaxRetries) {
            const QString language = m_currentLanguage;
            retryLater([this, language] { requestSetCards(language); });
            return;
        }
        // Falha nesta coleção: segue para a próxima; ela fica pendente para a próxima vez
        ++m_failures;
        ++m_setsDone;
        nextSet();
        return;
    }
    m_currentCards += cards;
    if (!nextPage.isEmpty()) {
        m_client->fetchPage(nextPage, m_currentLanguage, int(m_currentCards.size()),
                            [this](const QList<domain::Card> &more, const QString &next, const QString &e) {
                                onSetPage(more, next, e);
                            });
        return;
    }
    saveCurrentSet();
    if (m_currentLanguage == kDefaultLanguage && !m_sweptThisRun && !m_knownSets.contains(m_currentSet)) {
        // Coleção nova desde a última varredura: o português dela agora
        // (quase sempre uma requisição; 404 = não existe)
        requestSetCards(kPortuguese);
        return;
    }
    ++m_setsDone;
    notifyChanged();
    nextSet();
}

void MagicCatalogSync::saveCurrentSet()
{
    domain::CardSet set = m_sets.value(m_currentSet);
    if (m_currentLanguage != kDefaultLanguage) {
        if (m_currentCards.isEmpty())
            return; // coleção sem impressão em português
        set.language = m_currentLanguage;
        set.totalCount = int(m_currentCards.size());
        set.officialCount = set.totalCount;
    }
    if (!m_repository->saveSetCards(set, m_currentCards) || !m_repository->saveCardDetails(m_currentCards)) {
        ++m_failures;
        emit statusChanged(tr("Magic: erro ao gravar %1: %2").arg(set.name, m_repository->lastError()));
        return;
    }
    m_cardsSaved += int(m_currentCards.size());
}

bool MagicCatalogSync::portugueseSweepDue() const
{
    const QDateTime last = m_repository->sourceDocumentFetchedAt(kSource, kPortuguese, kSweepEndpoint, {});
    return !last.isValid() || last.daysTo(QDateTime::currentDateTimeUtc()) >= kPortugueseSweepDays;
}

void MagicCatalogSync::startPortugueseSweep()
{
    m_sweepCounts.clear();
    m_sweepCards = 0;
    m_sweepUrl.clear();
    emit statusChanged(tr("Magic: buscando as cartas em português..."));
    requestSweepPage();
}

void MagicCatalogSync::onSweepPage(const QList<domain::Card> &cards, const QString &nextPage, const QString &error)
{
    if (!error.isEmpty()) {
        if (catalog_sources::ScryfallClient::isThrottled(error) && m_retries < kMaxRetries) {
            // Repete a mesma página
            retryLater([this] { requestSweepPage(); });
            return;
        }
        ++m_failures;
        emit statusChanged(tr("Magic: varredura em português interrompida: %1").arg(error));
        notifyChanged(true);
        // Sem a varredura, as coleções novas buscam o português uma a uma
        m_sweptThisRun = false;
        nextSet();
        return;
    }

    // Agrupa a página por coleção e grava (cada coleção pode seguir na próxima página)
    QHash<QString, QList<domain::Card>> bySet;
    for (const domain::Card &card : cards) {
        if (m_sets.contains(card.setId)) // só coleções colecionáveis
            bySet[card.setId] << card;
    }
    for (auto it = bySet.begin(); it != bySet.end(); ++it) {
        QList<domain::Card> &setCards = it.value();
        const int before = m_sweepCounts.value(it.key());
        for (int i = 0; i < setCards.size(); ++i)
            setCards[i].position = before + i;
        m_sweepCounts[it.key()] = before + int(setCards.size());

        domain::CardSet set = m_sets.value(it.key());
        set.language = kPortuguese;
        set.totalCount = m_sweepCounts.value(it.key());
        set.officialCount = set.totalCount;
        if (!m_repository->saveSetCards(set, setCards) || !m_repository->saveCardDetails(setCards)) {
            ++m_failures;
            continue;
        }
        m_sweepCards += int(setCards.size());
    }
    emit statusChanged(tr("Magic: %1 cartas em português gravadas...").arg(m_sweepCards));
    notifyChanged();

    if (!nextPage.isEmpty()) {
        m_sweepUrl = nextPage;
        requestSweepPage();
        return;
    }
    QJsonObject summary;
    summary.insert(QStringLiteral("cards"), m_sweepCards);
    summary.insert(QStringLiteral("sets"), int(m_sweepCounts.size()));
    m_repository->saveSourceDocument(kSource, kPortuguese, kSweepEndpoint, {},
                                     QJsonDocument(summary).toJson(QJsonDocument::Compact));
    m_cardsSaved += m_sweepCards;
    notifyChanged(true);
    nextSet(); // depois do português, a impressão padrão das coleções novas ou alteradas
}

void MagicCatalogSync::requestSweepPage()
{
    auto onPage = [this](const QList<domain::Card> &cards, const QString &next, const QString &error) {
        onSweepPage(cards, next, error);
    };
    if (m_sweepUrl.isEmpty())
        m_client->fetchLanguageCards(kPortuguese, onPage);
    else
        m_client->fetchPage(m_sweepUrl, kPortuguese, 0, onPage);
}

void MagicCatalogSync::retryLater(const std::function<void()> &again)
{
    ++m_retries;
    emit statusChanged(tr("Magic: a Scryfall pediu para esperar; nova tentativa em %1 s...")
                           .arg(kRetryDelayMs / 1000 * m_retries));
    QTimer::singleShot(kRetryDelayMs * m_retries, this, again);
}

void MagicCatalogSync::notifyChanged(bool force)
{
    // Recarregar a grade é caro: no máximo a cada kNotifyEveryMs
    if (force || m_sinceNotify.elapsed() >= kNotifyEveryMs) {
        m_sinceNotify.restart();
        emit catalogChanged();
    }
}

void MagicCatalogSync::finish(bool ok)
{
    m_running = false;
    const QString summary =
        ok ? tr("Magic: catálogo atualizado (%1 cartas gravadas).").arg(m_cardsSaved)
           : tr("Magic: catálogo atualizado com %1 falha(s); o que faltou será buscado na próxima vez.")
                 .arg(m_failures);
    emit statusChanged(summary);
    emit finished(ok, summary);
}

} // namespace vx::services
