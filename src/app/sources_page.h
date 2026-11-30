#pragma once

#include <QWidget>

class QLabel;
class QPushButton;
class QTableWidget;

namespace vx::storage {
class CatalogRepository;
class ImageRepository;
}

// Página "Fontes de dados": de onde vêm as cartas, coleções e imagens, na
// ordem em que são usadas (regra R1, docs/regras-catalogo.md), com a licença,
// o endereço e o que cada fonte já trouxe para o banco e a biblioteca.
class SourcesPage : public QWidget
{
    Q_OBJECT

public:
    SourcesPage(vx::storage::CatalogRepository *catalog, vx::storage::ImageRepository *images,
                QWidget *parent = nullptr);

    // "2026-11-30 01:23:45" (UTC, do banco) -> "29/11/2026 22:23" (hora local)
    static QString formatFetchDate(const QString &utc);

public slots:
    // Lê os números e as pendências de novo (ao abrir a página e ao terminar
    // uma atualização)
    void refresh();
    // Enquanto as fontes são consultadas o botão fica desligado
    void setUpdating(bool updating);

signals:
    // "Atualizar": consultar as fontes de novo e completar o que falta
    void updateRequested();

private:
    void updatePending();

    vx::storage::CatalogRepository *m_catalog;
    vx::storage::ImageRepository *m_images;
    QTableWidget *m_table;
    QPushButton *m_updateButton;
    QLabel *m_pending;
    bool m_updating = false;
};
