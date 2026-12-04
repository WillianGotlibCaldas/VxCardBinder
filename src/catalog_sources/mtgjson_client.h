#pragma once

#include "domain/catalog.h"

#include <QByteArray>
#include <QList>
#include <QObject>

#include <functional>

class QNetworkAccessManager;

namespace vx::catalog_sources {

// Coleção na lista do MTGJSON (SetList.json), só o que o VxCardBinder usa
struct MtgjsonSetInfo
{
    QString code;            // como no MTGJSON ("M10", "CON")
    QString name;            // em inglês
    QString portugueseName;  // tradução "Portuguese (Brazil)", se houver
    bool hasPortuguese = false; // a coleção foi impressa em português
};

// Cliente dos arquivos públicos do MTGJSON (https://mtgjson.com, licença MIT).
// Usado só para completar o português que a Scryfall não tem (regra R1):
// nomes, tipos e textos impressos de "foreignData".
class MtgjsonClient : public QObject
{
    Q_OBJECT

public:
    using BodyCallback = std::function<void(QByteArray body, QString error)>;

    explicit MtgjsonClient(QNetworkAccessManager *network, QObject *parent = nullptr);

    void fetchSetList(BodyCallback callback);
    void fetchSet(const QString &code, BodyCallback callback);

    // Conversão do JSON. Públicas para teste.
    static QList<MtgjsonSetInfo> parseSetList(const QByteArray &json, QString *version, QString *error);
    // Cartas em português da coleção, no idioma `storeLanguage`. A carta de
    // duas faces vem uma vez (lado "a"), com o nome das duas faces.
    // `source_json` guarda só o objeto "foreignData" em português e os campos
    // de identificação da carta (o arquivo inteiro tem todos os idiomas).
    static QList<domain::Card> parsePortugueseCards(const QByteArray &json, const QString &storeLanguage,
                                                    QString *error);
    // Nome do arquivo da coleção: nomes reservados do Windows ganham "_" ("CON" -> "CON_")
    static QString fileCode(const QString &code);

    static const QString kPortugueseLanguage; // "Portuguese (Brazil)"

private:
    void get(const QString &url, BodyCallback callback);

    QNetworkAccessManager *m_network;
};

} // namespace vx::catalog_sources
