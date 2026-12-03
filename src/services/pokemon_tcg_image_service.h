#pragma once

#include <QObject>
#include <QStringList>

namespace vx::catalog_sources {
class PokemonTcgDataClient;
}

namespace vx::storage {
class CatalogRepository;
}

namespace vx::services {

// Completa as imagens de cartas físicas e os símbolos de coleção que o TCGdex
// não tem com os do pokemontcg.io (regra R1: última reserva, depois de todos
// os idiomas).
//
// Primeiro, os símbolos: lista de coleções (sets/en.json, guardada em
// source_documents e buscada de novo depois de 30 dias), ligada às coleções
// sem símbolo (PokemonTcgDataClient::matchSetSymbols) e gravada em
// extra_set_images. Coleções do TCG Pocket ficam de fora.
//
// Depois, para cada coleção com equivalente no pokemontcg.io e com cartas sem imagem:
//   1. usa a lista de cartas guardada em source_documents (regra R2), ou a
//      busca de novo se não houver ou tiver mais de 30 dias (regra R3);
//   2. liga cada carta pelo número e nome (PokemonTcgDataClient::matchImages);
//   3. grava a ligação em extra_card_images. O arquivo da imagem é baixado
//      depois pela biblioteca de imagens, como os demais.
// Uma coleção por vez. Coleção que falhar fica para a próxima abertura.
class PokemonTcgImageService : public QObject
{
    Q_OBJECT

public:
    PokemonTcgImageService(catalog_sources::PokemonTcgDataClient *client, storage::CatalogRepository *repository,
                           QObject *parent = nullptr);

public slots:
    void start();

signals:
    void statusChanged(const QString &message);
    // Cartas que passaram a ter imagem: a grade precisa recarregar
    void imagesFound(int count);
    // Coleções que passaram a ter símbolo: a lista de coleções precisa recarregar
    void setSymbolsFound(int count);
    void finished(bool ok);

private:
    void startSymbols();
    void matchSymbols(const QByteArray &json);
    void next();
    void match(const QString &setId, const QByteArray &json);

    catalog_sources::PokemonTcgDataClient *m_client;
    storage::CatalogRepository *m_repository;
    QStringList m_queue;
    int m_found = 0;
    int m_failed = 0;
    bool m_running = false;
};

} // namespace vx::services
