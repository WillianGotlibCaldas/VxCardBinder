#pragma once

#include "domain/catalog.h"
#include "domain/deck.h"

#include <QAbstractListModel>
#include <QHash>
#include <QMultiHash>
#include <QStringList>

namespace vx::ui {

// Lista plana de cartas do catálogo para a grade da janela principal.
// Cada acabamento da carta (básica, foil, reverse foil) é uma linha; carta
// sem variantes conhecidas ocupa uma linha só, sem TAG.
class CardListModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Role {
        CardIdRole = Qt::UserRole + 1,
        SetKeyRole,   // id da coleção (igual em todos os idiomas), usado no filtro
        LanguageRole, // idioma da versão exibida (regra R1)
        SetNameRole,
        NumberRole,
        RarityRole,
        ImageUrlRole,
        DetailsLoadedRole,
        VariantRole,    // domain::CardVariant da linha
        VariantTagRole, // "B", "F", "RF" ou vazio
        QuantityRole,   // quantas cópias o usuário tem deste acabamento (editável)
        GameRole,       // int(domain::Game) da biblioteca: decide o desenho da raridade
        SetSymbolRole,  // URL do símbolo da coleção da carta (raridade de Magic)
    };

    static constexpr int kMaxQuantity = 999;

    explicit CardListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    // Só QuantityRole é editável (0 a kMaxQuantity).
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;

    void setEntries(QList<domain::CatalogEntry> entries);
    // Jogo da biblioteca (Pokémon por padrão) e símbolo de cada coleção
    // (id -> URL), usados no desenho da raridade
    void setGame(domain::Game game) { m_game = game; }
    domain::Game game() const { return m_game; }
    void setSetSymbols(QHash<QString, QString> symbols) { m_setSymbols = std::move(symbols); }
    // Coleção do usuário, carregada do banco. Só emite quantityChanged ao
    // mover a quantidade de uma carta cujas variantes passaram a ser conhecidas.
    void setQuantities(domain::OwnedQuantities quantities);
    void applyRarity(const QString &language, const QString &rarity, const QStringList &cardIds);
    void markRaritiesChecked(const QString &language);
    // Detalhe completo recém-salvo (regra R2): atualiza raridade, ilustrador e
    // variantes. Variantes vindas de outro idioma só completam as desconhecidas.
    void applyCardDetails(const QList<domain::Card> &cards);
    void notifyImageReady(const QString &imageUrl);

    // Número de cartas (sem contar acabamentos).
    int cardCount() const { return static_cast<int>(m_entries.size()); }

    // Linha da carta com esse acabamento; se ele não existir na carta, a
    // primeira linha dela. Inválido se a carta não estiver no catálogo.
    QModelIndex indexOfCard(const QString &cardId, int variant) const;

    // "001/226"; sem total oficial (promo), só "001".
    static QString formatNumber(const QString &localId, int officialCount);

signals:
    // Quantidade mudou e precisa ser salva (0 = apagar).
    void quantityChanged(const QString &cardId, int variant, int quantity);

private:
    struct Row
    {
        int entry;
        domain::CardVariant variant;
    };

    void rebuildRows();
    void rebuildIndex();
    void rebuildFirstRows();
    // Linhas da carta mudam quando as variantes mudam
    void replaceVariants(int entry, int newVariants);
    void emitEntryChanged(int entry, const QList<int> &roles);
    // Quantidade guardada antes de as variantes serem conhecidas passa para o
    // primeiro acabamento da carta.
    void adoptUnknownQuantity(int entry);
    int quantity(const Row &row) const;

    domain::OwnedQuantities m_quantities;

    QList<domain::CatalogEntry> m_entries;
    domain::Game m_game = domain::Game::Pokemon;
    QHash<QString, QString> m_setSymbols; // id da coleção -> URL do símbolo
    QList<Row> m_rows;
    QList<int> m_firstRow; // primeira linha de cada carta
    QHash<QString, int> m_entryByKey; // idioma/id
    QHash<QString, int> m_entryById;  // id (uma carta por id no catálogo)
    QMultiHash<QString, int> m_entriesByImage;
};

} // namespace vx::ui
