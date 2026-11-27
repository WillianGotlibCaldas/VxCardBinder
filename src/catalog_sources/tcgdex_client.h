#pragma once

#include "domain/catalog.h"

#include <QByteArray>
#include <QObject>

#include <functional>

class QNetworkAccessManager;

namespace vx::catalog_sources {

// Cliente da API pública TCGdex (https://tcgdex.dev), Pokémon TCG.
// As chamadas são assíncronas; o callback roda na thread do objeto.
// Em caso de falha, `error` vem preenchido e os demais valores vazios.
class TcgdexClient : public QObject
{
    Q_OBJECT

public:
    using SetsCallback = std::function<void(QList<domain::CardSet> sets, QString error)>;
    using SetCallback = std::function<void(domain::CardSet set, QList<domain::Card> cards, QString error)>;
    using CardCallback = std::function<void(domain::Card card, QString error)>;

    TcgdexClient(QNetworkAccessManager *network, QString language, QObject *parent = nullptr);

    QString language() const { return m_language; }

    void fetchSets(SetsCallback callback);
    void fetchSet(const QString &setId, SetCallback callback);
    void fetchCard(const QString &cardId, CardCallback callback);

    // Conversão do JSON da API. Públicas para teste.
    static QList<domain::CardSet> parseSetList(const QByteArray &json, QString *error);
    static bool parseSet(const QByteArray &json, domain::CardSet *set, QList<domain::Card> *cards, QString *error);
    static bool parseCard(const QByteArray &json, domain::Card *card, QString *error);

private:
    void get(const QString &path, std::function<void(QByteArray body, QString error)> callback);

    QNetworkAccessManager *m_network;
    QString m_language;
};

} // namespace vx::catalog_sources
