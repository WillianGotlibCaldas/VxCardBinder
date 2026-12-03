#pragma once

#include <QList>
#include <QStringList>
#include <QWidget>

class QLabel;
class QPushButton;
class QTableWidget;

// Uma linha da tabela de fontes. `count` e `fetched` já vêm formatados.
struct SourceRow
{
    QString priority;
    QString name;
    QString url;
    QString provides;
    QString license;
    QString count;
    QString fetched;
};

// O que a página mostra para um jogo: cada módulo de jogo descreve as suas
// fontes (regra R1, docs/regras-catalogo.md).
class SourcesDescription
{
public:
    virtual ~SourcesDescription() = default;
    // Nota de direitos no rodapé
    virtual QString notice() const = 0;
    // Linhas da tabela, com os números do momento
    virtual QList<SourceRow> rows() const = 0;
    // O que ainda falta buscar ("• 3 coleções..."); vazio = nada
    virtual QStringList pending() const = 0;
};

// Página "Fontes de dados": de onde vêm as cartas, coleções e imagens, na
// ordem em que são usadas, com a licença, o endereço e o que cada fonte já
// trouxe para o banco e a biblioteca.
class SourcesPage : public QWidget
{
    Q_OBJECT

public:
    explicit SourcesPage(const SourcesDescription *description, QWidget *parent = nullptr);

    // "2026-11-30 01:23:45" (UTC, do banco) -> "29/11/2026 22:23" (hora local)
    static QString formatFetchDate(const QString &utc);
    // Número com separador de milhar do idioma do sistema
    static QString formatNumber(int value);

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

    const SourcesDescription *m_description;
    QTableWidget *m_table;
    QPushButton *m_updateButton;
    QLabel *m_pending;
    QLabel *m_notice;
    bool m_updating = false;
};
