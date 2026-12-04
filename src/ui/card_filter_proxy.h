#pragma once

#include <QHash>
#include <QSortFilterProxyModel>
#include <QStringList>

namespace vx::ui {

// Filtro da grade de cartas: coleção escolhida no menu lateral + posse
// (todas, as que o usuário tem, as que não tem).
class CardFilterProxy : public QSortFilterProxyModel
{
    Q_OBJECT

public:
    enum class Ownership { All, Owned, Missing };

    explicit CardFilterProxy(QObject *parent = nullptr);

    // "Todas" no menu lateral: cartas de todas as coleções
    static inline const QString kAllSets = QStringLiteral("*");

    // Vazio: nenhuma coleção, nenhuma carta. kAllSets: todas.
    void setSetId(const QString &setId);
    QString setId() const { return m_setId; }

    // Ordem das coleções (a do menu lateral). Em "Todas", as cartas seguem
    // essa ordem e, dentro da coleção, a ordem do catálogo.
    void setSetOrder(const QStringList &setIds);

    void setOwnership(Ownership ownership);
    Ownership ownership() const { return m_ownership; }

    // Busca por nome em qualquer idioma do catálogo (português ou inglês),
    // sem diferenciar maiúsculas nem acentos. Vazio: sem busca.
    void setSearchText(const QString &text);
    QString searchText() const { return m_search; }

    void setSourceModel(QAbstractItemModel *model) override;

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;

private:
    // Posição da coleção de cada linha do modelo, calculada uma vez por
    // ordenação: com o catálogo inteiro (100 mil cartas) a ordenação compara
    // milhões de pares, e ler a coleção de cada um travava a janela.
    void invalidateRanks() { m_rowRank.clear(); }
    int rowRank(int sourceRow) const;

    QString m_setId;
    QHash<QString, int> m_setRank;
    mutable QList<int> m_rowRank;
    QList<QMetaObject::Connection> m_rankConnections;
    Ownership m_ownership = Ownership::All;
    QString m_search;    // texto digitado (aparado)
    QString m_searchKey; // domain::searchKey(m_search)
};

} // namespace vx::ui
