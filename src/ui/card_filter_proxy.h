#pragma once

#include <QSortFilterProxyModel>

namespace vx::ui {

// Filtro da grade de cartas: coleção escolhida no menu lateral + posse
// (todas, as que o usuário tem, as que não tem).
class CardFilterProxy : public QSortFilterProxyModel
{
    Q_OBJECT

public:
    enum class Ownership { All, Owned, Missing };

    explicit CardFilterProxy(QObject *parent = nullptr);

    // Vazio: nenhuma coleção, nenhuma carta.
    void setSetId(const QString &setId);
    QString setId() const { return m_setId; }

    void setOwnership(Ownership ownership);
    Ownership ownership() const { return m_ownership; }

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    QString m_setId;
    Ownership m_ownership = Ownership::All;
};

} // namespace vx::ui
