#pragma once

#include "domain/catalog.h"

#include <QDateTime>
#include <QSqlDatabase>
#include <QStringList>

#include <functional>

namespace vx::storage {

// Leitura e gravação do catálogo (coleções e cartas). Toda SQL do catálogo fica aqui.
// Coleções e cartas são identificadas por (idioma, id).
class CatalogRepository
{
public:
    explicit CatalogRepository(QSqlDatabase db);

    // Insere ou atualiza coleções da lista da fonte. Não apaga as que sumiram
    // e não altera o controle de sincronização das cartas.
    bool upsertSets(const QList<domain::CardSet> &sets);

    // Coleções do idioma cuja lista de cartas mudou desde a última sincronização
    // (coleção nova ou total de cartas diferente) ou ainda sem o JSON de
    // detalhe da coleção (regra R2).
    QStringList setsNeedingCardSync(const QString &language) const;

    // Grava a coleção e suas cartas e marca a coleção como sincronizada.
    // Não apaga raridade e outros detalhes já gravados.
    bool saveSetCards(const domain::CardSet &set, const QList<domain::Card> &cards);

    // Grava a mesma raridade para várias cartas de um idioma.
    bool updateRarity(const QString &language, const QString &rarity, const QStringList &cardIds);

    // Marca todas as cartas do idioma como já consultadas (inclusive as sem raridade).
    bool markRaritiesChecked(const QString &language);

    int countCardsMissingRarity(const QString &language) const;

    // Grava o detalhe completo de cartas já existentes (regra R2): JSON
    // original, nível "detalhe", raridade, categoria e ilustrador.
    bool saveCardDetails(const QList<domain::Card> &cards);

    // Respostas que não são coleção nem carta (regra R2).
    bool saveSourceDocument(const QString &source, const QString &language, const QString &endpoint,
                            const QString &key, const QByteArray &json);
    QByteArray sourceDocument(const QString &source, const QString &language, const QString &endpoint,
                              const QString &key) const;
    // Data da busca do documento (UTC); inválida se não houver
    QDateTime sourceDocumentFetchedAt(const QString &source, const QString &language, const QString &endpoint,
                                      const QString &key) const;

    // Imagens de fontes fora do catálogo (ex.: pokemontcg.io), usadas só
    // quando nenhum idioma tem imagem da carta
    struct ExtraCardImage
    {
        QString cardId;
        QString imageUrl;
        QString sourceCardId;
    };
    bool saveExtraCardImages(const QString &source, const QList<ExtraCardImage> &images);

    // Símbolo de coleção de fontes fora do catálogo, usado só quando nenhum
    // idioma tem um símbolo que possa ser baixado
    struct ExtraSetImage
    {
        QString setId;
        QString symbolUrl;
        QString sourceSetId;
    };
    bool saveExtraSetImages(const QString &source, const QList<ExtraSetImage> &images);
    // Coleções com cartas e sem símbolo utilizável em nenhum idioma nem em
    // outra fonte. Só id, nome, série e data vêm preenchidos, do
    // `nameLanguage` quando houver.
    QList<domain::CardSet> setsWithoutSymbol(const QString &nameLanguage) const;

    // Resumo do que cada fonte trouxe, para a tela "Fontes de dados".
    // Datas no formato do banco ("aaaa-mm-dd hh:mm:ss", UTC).
    struct SourceStatistics
    {
        QHash<QString, int> cardsByLanguage;
        QHash<QString, int> setsByLanguage;
        QHash<QString, QString> lastFetchByLanguage;   // cartas e coleções
        QHash<QString, int> extraImagesBySource;       // extra_card_images
        QHash<QString, QString> lastDocumentBySource;  // source_documents
    };
    SourceStatistics sourceStatistics() const;
    // Cartas sem imagem em nenhum idioma nem em outra fonte
    int countCardsWithoutAnyImage() const;

    // Quantas cartas o idioma tem em cada coleção (id da coleção -> cartas)
    QHash<QString, int> cardCountsBySet(const QString &language) const;
    // Cartas da coleção sem imagem em nenhum idioma nem em outra fonte. Só id,
    // localId e nome vêm preenchidos, do `nameLanguage` quando houver.
    QList<domain::Card> cardsWithoutImage(const QString &setId, const QString &nameLanguage) const;

    // Cartas dos idiomas dados ainda sem detalhe completo, ou com detalhe mais
    // velho que `staleDays` (regra R3). Só language e id vêm preenchidos.
    // Ordem: idioma na ordem da lista, depois coleção e posição.
    QList<domain::Card> cardsNeedingDetail(const QStringList &languages, int limit, int staleDays) const;
    // Mesmo critério, restrito a estes ids (cartas visíveis na tela).
    QList<domain::Card> cardsNeedingDetailFor(const QStringList &languages, const QStringList &ids,
                                              int staleDays) const;
    int countCardsNeedingDetail(const QStringList &languages, int staleDays) const;

    // JSON original guardado de uma carta (vazio se não houver).
    QString cardSourceJson(const QString &language, const QString &id) const;

    // Calcula os acabamentos (coluna variants) das cartas cujo JSON mudou, até
    // limit cartas por chamada, numa transação. Devolve quantas calculou; 0 =
    // nada pendente. A leitura do catálogo fica rápida sem abrir os JSONs.
    int fillMissingVariants(int limit = 2000);

    // Idiomas em ordem de preferência para a leitura do catálogo (regra R1,
    // docs/regras-catalogo.md). Idiomas fora da lista não são exibidos.
    void setLanguagePriority(QStringList languages) { m_languagePriority = std::move(languages); }
    QStringList languagePriority() const { return m_languagePriority; }

    // Idiomas cujas cartas só existem na versão básica (ex.: base do TCG
    // Pocket, jogo digital). Vale quando nenhum idioma informa as variantes.
    void setNormalOnlyLanguages(QStringList languages) { m_normalOnlyLanguages = std::move(languages); }
    QStringList normalOnlyLanguages() const { return m_normalOnlyLanguages; }

    // Todas as coleções, como vieram de cada idioma.
    QList<domain::CardSet> loadSets() const;

    // Uma coleção por id, com os dados do idioma preferido; só as que têm
    // cartas. Da mais recente para a mais antiga, sem agrupar por série.
    QList<domain::CardSet> loadDisplaySets() const;

    // Uma carta por id, na versão do idioma preferido. Imagem ausente é
    // completada com a do próximo idioma que a tenha. As variantes (B/F/RF)
    // vêm do idioma preferido que as informe.
    QList<domain::CatalogEntry> loadCatalog() const;

    QString lastError() const { return m_lastError; }

private:
    bool fail(const QString &message) const;
    bool inTransaction(const std::function<bool()> &work);
    bool upsertSet(const domain::CardSet &set);
    bool prepareWithPriority(QSqlQuery &query, const QString &sqlAfterCtes) const;

    QSqlDatabase m_db;
    QStringList m_languagePriority;
    QStringList m_normalOnlyLanguages;
    mutable QString m_lastError;
};

} // namespace vx::storage
