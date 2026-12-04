#include "services/mtgjson_import_service.h"

#include "storage/catalog_repository.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace vx::services {

namespace {

const QString kSource = QStringLiteral("mtgjson");
const QString kDocLanguage = QStringLiteral("pt");
const QString kSetListEndpoint = QStringLiteral("setlist");
const QString kSetEndpoint = QStringLiteral("set");
const QString kDefaultLanguage = QStringLiteral("en");
const QString kScryfallPortuguese = QStringLiteral("pt");
constexpr int kNotifyEveryMs = 4'000;

// Resumo da lista guardado no banco (o arquivo inteiro tem 12 MB, com decks)
QByteArray summarize(const QList<catalog_sources::MtgjsonSetInfo> &sets, const QString &version)
{
    QJsonArray array;
    for (const catalog_sources::MtgjsonSetInfo &info : sets) {
        if (!info.hasPortuguese && info.portugueseName.isEmpty())
            continue;
        QJsonObject object;
        object.insert(QStringLiteral("code"), info.code);
        object.insert(QStringLiteral("name"), info.name);
        object.insert(QStringLiteral("pt"), info.portugueseName);
        object.insert(QStringLiteral("printedInPt"), info.hasPortuguese);
        array.append(object);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), version);
    root.insert(QStringLiteral("sets"), array);
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

QList<catalog_sources::MtgjsonSetInfo> unsummarize(const QByteArray &json, QString *version)
{
    QList<catalog_sources::MtgjsonSetInfo> sets;
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    *version = root.value(QLatin1String("version")).toString();
    for (const QJsonValue &value : root.value(QLatin1String("sets")).toArray()) {
        const QJsonObject object = value.toObject();
        catalog_sources::MtgjsonSetInfo info;
        info.code = object.value(QLatin1String("code")).toString();
        info.name = object.value(QLatin1String("name")).toString();
        info.portugueseName = object.value(QLatin1String("pt")).toString();
        info.hasPortuguese = object.value(QLatin1String("printedInPt")).toBool();
        sets << info;
    }
    return sets;
}

} // namespace

const QString MtgjsonImportService::kLanguage = QStringLiteral("pt-mtgjson");

MtgjsonImportService::MtgjsonImportService(catalog_sources::MtgjsonClient *client,
                                           storage::CatalogRepository *repository, QObject *parent)
    : QObject(parent)
    , m_client(client)
    , m_repository(repository)
{
}

QStringList MtgjsonImportService::setsToImport(const QList<catalog_sources::MtgjsonSetInfo> &sets,
                                               const QHash<QString, int> &ptCounts,
                                               const QHash<QString, int> &defaultCounts,
                                               const QStringList &alreadyImported)
{
    QStringList codes;
    for (const catalog_sources::MtgjsonSetInfo &info : sets) {
        const QString id = info.code.toLower();
        if (!info.hasPortuguese || alreadyImported.contains(info.code))
            continue;
        const int inDefault = defaultCounts.value(id);
        if (inDefault == 0)
            continue; // coleção fora do catálogo (digital, fichas...)
        if (ptCounts.value(id) < inDefault)
            codes << info.code;
    }
    return codes;
}

void MtgjsonImportService::start()
{
    if (m_running)
        return;
    m_running = true;
    m_cards = 0;
    m_done = 0;
    m_failures = 0;
    m_sinceNotify.start();

    const QDateTime fetched = m_repository->sourceDocumentFetchedAt(kSource, kDocLanguage, kSetListEndpoint, {});
    if (fetched.isValid() && fetched.daysTo(QDateTime::currentDateTimeUtc()) < kSetListDays) {
        const QByteArray saved = m_repository->sourceDocument(kSource, kDocLanguage, kSetListEndpoint, {});
        onSetList(unsummarize(saved, &m_version));
        return;
    }
    emit statusChanged(tr("Magic: buscando a lista de coleções do MTGJSON..."));
    m_client->fetchSetList([this](const QByteArray &body, const QString &error) {
        if (!error.isEmpty()) {
            ++m_failures;
            emit statusChanged(tr("Magic: MTGJSON indisponível: %1").arg(error));
            finish();
            return;
        }
        QString parseError;
        const QList<catalog_sources::MtgjsonSetInfo> sets =
            catalog_sources::MtgjsonClient::parseSetList(body, &m_version, &parseError);
        if (!parseError.isEmpty()) {
            ++m_failures;
            emit statusChanged(parseError);
            finish();
            return;
        }
        m_repository->saveSourceDocument(kSource, kDocLanguage, kSetListEndpoint, {}, summarize(sets, m_version));
        onSetList(sets);
    });
}

void MtgjsonImportService::onSetList(const QList<catalog_sources::MtgjsonSetInfo> &sets)
{
    m_sets = sets;
    saveSetNames();

    QStringList imported;
    for (const catalog_sources::MtgjsonSetInfo &info : m_sets) {
        if (m_repository->sourceDocumentFetchedAt(kSource, kDocLanguage, kSetEndpoint, info.code).isValid())
            imported << info.code;
    }
    m_pending = setsToImport(m_sets, m_repository->cardCountsBySet(kScryfallPortuguese),
                             m_repository->cardCountsBySet(kDefaultLanguage), imported);
    m_total = int(m_pending.size());
    nextSet();
}

void MtgjsonImportService::saveSetNames()
{
    // Nome da coleção em português (o da Scryfall é só em inglês)
    QHash<QString, domain::CardSet> defaults;
    for (const domain::CardSet &set : m_repository->loadSets()) {
        if (set.language == kDefaultLanguage)
            defaults.insert(set.id, set);
    }
    QList<domain::CardSet> named;
    for (const catalog_sources::MtgjsonSetInfo &info : m_sets) {
        const auto it = defaults.constFind(info.code.toLower());
        if (it == defaults.constEnd() || info.portugueseName.isEmpty())
            continue;
        domain::CardSet set = *it;
        set.language = kLanguage;
        set.name = info.portugueseName;
        QJsonObject source;
        source.insert(QStringLiteral("code"), info.code);
        source.insert(QStringLiteral("translation"), info.portugueseName);
        set.sourceJson = QString::fromUtf8(QJsonDocument(source).toJson(QJsonDocument::Compact));
        set.detailLevel = domain::DetailListItem;
        named << set;
    }
    if (!named.isEmpty() && m_repository->upsertSets(named))
        emit catalogChanged();
}

void MtgjsonImportService::nextSet()
{
    if (m_pending.isEmpty()) {
        finish();
        return;
    }
    const QString code = m_pending.takeFirst();
    emit statusChanged(tr("Magic: português do MTGJSON, coleção %1 de %2 (%3)")
                           .arg(m_done + 1)
                           .arg(m_total)
                           .arg(code));
    m_client->fetchSet(code, [this, code](const QByteArray &body, const QString &error) { onSet(code, body, error); });
}

void MtgjsonImportService::onSet(const QString &code, const QByteArray &body, const QString &error)
{
    ++m_done;
    if (!error.isEmpty()) {
        ++m_failures; // tenta de novo na próxima atualização
        nextSet();
        return;
    }
    QString parseError;
    const QList<domain::Card> cards = catalog_sources::MtgjsonClient::parsePortugueseCards(body, kLanguage, &parseError);
    if (!parseError.isEmpty()) {
        ++m_failures;
        nextSet();
        return;
    }
    if (!cards.isEmpty()) {
        domain::CardSet set;
        for (const domain::CardSet &known : m_repository->loadSets()) {
            if (known.id == code.toLower() && (set.id.isEmpty() || known.language == kLanguage))
                set = known;
        }
        set.language = kLanguage;
        set.id = code.toLower();
        if (set.name.isEmpty())
            set.name = code;
        set.totalCount = int(cards.size());
        set.officialCount = set.totalCount;
        set.sourceJson.clear(); // não substitui o JSON da tradução do nome
        if (!m_repository->saveSetCards(set, cards) || !m_repository->saveCardDetails(cards)) {
            ++m_failures;
            nextSet();
            return;
        }
        m_cards += int(cards.size());
    }
    QJsonObject summary;
    summary.insert(QStringLiteral("cards"), int(cards.size()));
    summary.insert(QStringLiteral("version"), m_version);
    m_repository->saveSourceDocument(kSource, kDocLanguage, kSetEndpoint, code,
                                     QJsonDocument(summary).toJson(QJsonDocument::Compact));
    if (m_sinceNotify.elapsed() >= kNotifyEveryMs) {
        m_sinceNotify.restart();
        emit catalogChanged();
    }
    nextSet();
}

void MtgjsonImportService::finish()
{
    m_running = false;
    if (m_cards > 0)
        emit catalogChanged();
    const QString summary = m_failures == 0
        ? tr("Magic: português do MTGJSON em dia (%1 cartas novas).").arg(m_cards)
        : tr("Magic: português do MTGJSON com %1 falha(s); tenta de novo na próxima atualização.").arg(m_failures);
    emit statusChanged(summary);
    emit finished(m_failures == 0, summary);
}

} // namespace vx::services
