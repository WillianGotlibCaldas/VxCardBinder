#pragma once

#include "domain/catalog.h"

#include <QAbstractListModel>
#include <QHash>
#include <QMultiHash>
#include <QStringList>

namespace vx::ui {

// Lista plana de cartas do catálogo para a grade da janela principal.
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
    };

    explicit CardListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;

    void setEntries(QList<domain::CatalogEntry> entries);
    void applyRarity(const QString &language, const QString &rarity, const QStringList &cardIds);
    void markRaritiesChecked(const QString &language);
    // Detalhe completo recém-salvo (regra R2): atualiza raridade e ilustrador
    void applyCardDetails(const QList<domain::Card> &cards);
    void notifyImageReady(const QString &imageUrl);

    // "001/226"; sem total oficial (promo), só "001".
    static QString formatNumber(const QString &localId, int officialCount);

private:
    void rebuildIndex();

    QList<domain::CatalogEntry> m_entries;
    QHash<QString, int> m_rowByKey;
    QMultiHash<QString, int> m_rowsByImage;
};

} // namespace vx::ui
