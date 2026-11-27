#pragma once

#include "domain/catalog.h"

#include <QByteArray>
#include <QObject>
#include <QStringList>
#include <QUrlQuery>

#include <functional>

class QNetworkAccessManager;

namespace vx::catalog_sources {

// Cliente da API pública TCGdex (https://tcgdex.dev), Pokémon TCG.
// `language` é o código da API: "pt" (TCG físico), "pt-br" (TCG Pocket), "en"...
// As chamadas são assíncronas; o callback roda na thread do objeto.
// Em caso de falha, `error` vem preenchido e os demais valores vazios.
class TcgdexClient : public QObject
{
    Q_OBJECT

public:
    using SetsCallback = std::function<void(QList<domain::CardSet> sets, QString error)>;
    using SetCallback = std::function<void(domain::CardSet set, QList<domain::Card> cards, QString error)>;
    using CardCallback = std::function<void(domain::Card card, QString error)>;
    // `raw` é a resposta original, para ser guardada (regra R2)
    using StringsCallback = std::function<void(QStringList values, QString error, QByteArray raw)>;

    explicit TcgdexClient(QNetworkAccessManager *network, QObject *parent = nullptr);

    // A fonte pediu para desacelerar (HTTP 429 ou 503). Não é falha do dado:
    // quem chamou deve esperar e tentar de novo (regra R3).
    static bool isThrottled(const QString &error);

    void fetchSets(const QString &language, SetsCallback callback);
    void fetchSet(const QString &language, const QString &setId, SetCallback callback);
    void fetchCard(const QString &language, const QString &cardId, CardCallback callback);

    // Lista de raridades do idioma (ex.: "Comum", "Rara Holo").
    void fetchRarities(const QString &language, StringsCallback callback);
    // Ids das cartas com exatamente essa raridade, em uma só requisição.
    void fetchCardIdsByRarity(const QString &language, const QString &rarity, StringsCallback callback);

    // Conversão do JSON da API. Públicas para teste.
    static QList<domain::CardSet> parseSetList(const QByteArray &json, const QString &language, QString *error);
    static bool parseSet(const QByteArray &json, const QString &language,
                         domain::CardSet *set, QList<domain::Card> *cards, QString *error);
    static bool parseCard(const QByteArray &json, const QString &language, domain::Card *card, QString *error);
    static QStringList parseStringList(const QByteArray &json, QString *error);
    static QStringList parseCardIds(const QByteArray &json, QString *error);

private:
    void get(const QString &language, const QString &path, const QUrlQuery &query,
             std::function<void(QByteArray body, QString error)> callback);

    QNetworkAccessManager *m_network;
};

} // namespace vx::catalog_sources
