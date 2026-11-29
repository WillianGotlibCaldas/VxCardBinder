#pragma once

#include "domain/catalog.h"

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
    };

    explicit CardListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;

    void setEntries(QList<domain::CatalogEntry> entries);
    void applyRarity(const QString &language, const QString &rarity, const QStringList &cardIds);
    void markRaritiesChecked(const QString &language);
    // Detalhe completo recém-salvo (regra R2): atualiza raridade, ilustrador e
    // variantes. Variantes vindas de outro idioma só completam as desconhecidas.
    void applyCardDetails(const QList<domain::Card> &cards);
    void notifyImageReady(const QString &imageUrl);

    // Número de cartas (sem contar acabamentos).
    int cardCount() const { return static_cast<int>(m_entries.size()); }

    // "001/226"; sem total oficial (promo), só "001".
    static QString formatNumber(const QString &localId, int officialCount);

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

    QList<domain::CatalogEntry> m_entries;
    QList<Row> m_rows;
    QList<int> m_firstRow; // primeira linha de cada carta
    QHash<QString, int> m_entryByKey; // idioma/id
    QHash<QString, int> m_entryById;  // id (uma carta por id no catálogo)
    QMultiHash<QString, int> m_entriesByImage;
};

} // namespace vx::ui
