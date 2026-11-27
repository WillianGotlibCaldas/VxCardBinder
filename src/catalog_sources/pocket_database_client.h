#pragma once

#include "domain/catalog.h"

#include <QByteArray>
#include <QObject>

#include <functional>

class QNetworkAccessManager;

namespace vx::catalog_sources {

// Base de dados comunitária do TCG Pocket (github.com/flibustier/pokemon-tcg-pocket-database,
// licença MIT), servida em arquivos JSON pela CDN jsDelivr. Sem chave.
// Os ids gerados seguem o formato do TCGdex ("A1-001", "P-A-001"), para que a
// mesma carta seja reconhecida entre as fontes (regra R1).
// A fonte não publica imagens por carta; elas vêm de outra fonte com o mesmo id.
class PocketDatabaseClient : public QObject
{
    Q_OBJECT

public:
    struct Catalog
    {
        QList<domain::CardSet> sets;
        QList<domain::Card> cards;
    };
    using CatalogCallback = std::function<void(Catalog catalog, QString error)>;

    // `dataLanguage`: idioma dos arquivos da fonte ("pt" -> cards.pt.json).
    // `catalogLanguage`: código gravado no banco (ex.: "pt-pocketdb").
    PocketDatabaseClient(QNetworkAccessManager *network, QString dataLanguage, QString catalogLanguage,
                         QObject *parent = nullptr);

    QString catalogLanguage() const { return m_catalogLanguage; }

    void fetchCatalog(CatalogCallback callback);

    // Conversão dos arquivos. Públicas para teste.
    static QList<domain::CardSet> parseSets(const QByteArray &json, const QString &catalogLanguage,
                                            const QString &nameLanguage, QString *error);
    static QList<domain::Card> parseCards(const QByteArray &json, const QString &catalogLanguage, QString *error);
    static QString setIdFor(const QString &code);  // "PROMO-A" -> "P-A"
    static QString rarityName(const QString &code); // "C" -> "One Diamond" (nomes do TCGdex)

private:
    void get(const QString &file, std::function<void(QByteArray body, QString error)> callback);

    QNetworkAccessManager *m_network;
    QString m_dataLanguage;
    QString m_catalogLanguage;
};

} // namespace vx::catalog_sources
