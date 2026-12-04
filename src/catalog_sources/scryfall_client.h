#pragma once

#include "domain/catalog.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QTimer>

#include <functional>

class QNetworkAccessManager;

namespace vx::catalog_sources {

// Cliente da API pública da Scryfall (https://scryfall.com/docs/api), Magic: The Gathering.
// Idiomas no código da Scryfall: "en", "pt" (português do Brasil)...
// Respeita o limite da API: um pedido por vez, com intervalo mínimo entre eles
// (buscas mais espaçadas), e envia User-Agent e Accept, que a API exige.
// Os callbacks rodam na thread do objeto. Em caso de falha, `error` vem preenchido.
class ScryfallClient : public QObject
{
    Q_OBJECT

public:
    using SetsCallback = std::function<void(QList<domain::CardSet> sets, QString error)>;
    // `nextPage` vazio = última página. Busca sem resultado (404) não é erro.
    using PageCallback = std::function<void(QList<domain::Card> cards, QString nextPage, QString error)>;

    explicit ScryfallClient(QNetworkAccessManager *network, QObject *parent = nullptr);

    // A fonte pediu para desacelerar (HTTP 429 ou 503): esperar e tentar de novo.
    static bool isThrottled(const QString &error);

    // Coleções físicas colecionáveis (sem digitais, fichas e memorabilia).
    void fetchSets(SetsCallback callback);
    // Primeira página das impressões da coleção no idioma; as seguintes vêm por fetchPage.
    // `language` vazio = impressão padrão da Scryfall (normalmente em inglês).
    void fetchSetCards(const QString &setCode, const QString &language, int firstPosition, PageCallback callback);
    // Todas as impressões de um idioma, de todas as coleções (varredura).
    void fetchLanguageCards(const QString &language, PageCallback callback);
    // Página seguinte de uma busca; `storeLanguage` é gravado nas cartas.
    void fetchPage(const QString &url, const QString &storeLanguage, int firstPosition, PageCallback callback);

    // Conversão do JSON da API. Públicas para teste.
    static bool isCollectibleSet(const QJsonObject &set);
    static QList<domain::CardSet> parseSets(const QByteArray &json, QString *error);
    // `storeLanguage`: idioma gravado nas cartas ("en" para a impressão padrão)
    static QList<domain::Card> parseCardPage(const QByteArray &json, const QString &storeLanguage,
                                             int firstPosition, QString *nextPage, QString *error);
    static bool parseCard(const QJsonObject &card, const QString &storeLanguage, domain::Card *out);
    // Id da carta, igual em todos os idiomas: "<coleção>-<número>" ("dmu-21")
    static QString cardId(const QString &setCode, const QString &collectorNumber);
    // URL base da imagem da frente, sem tamanho nem extensão:
    // https://cards.scryfall.io/front/8/4/<uuid>
    static QString imageBaseUrl(const QJsonObject &card);
    // Raridade em português ("common" -> "Comum")
    static QString rarityName(const QString &rarity);

    // Intervalos entre pedidos (ms). Públicos para teste.
    static constexpr int kApiIntervalMs = 110;
    static constexpr int kSearchIntervalMs = 550;

private:
    struct Pending
    {
        QString url;
        bool search = false;
        std::function<void(QByteArray body, int status, QString error)> callback;
    };
    void enqueue(const QString &url, bool search, std::function<void(QByteArray, int, QString)> callback);
    void pump();
    void pageRequest(const QString &url, const QString &storeLanguage, int firstPosition, PageCallback callback);

    QNetworkAccessManager *m_network;
    QList<Pending> m_queue;
    bool m_busy = false;
    QElapsedTimer m_sinceLast;
    int m_lastInterval = 0;
    QTimer m_wait;
};

} // namespace vx::catalog_sources
