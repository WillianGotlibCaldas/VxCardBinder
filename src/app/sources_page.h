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

// Tudo o que a página mostra, de uma vez. Contar as cartas leva segundos em
// bibliotecas grandes: é montado fora da thread da janela (CatalogLoader).
struct SourcesSnapshot
{
    QString notice;
    QList<SourceRow> rows;
    QStringList pending;

    static SourcesSnapshot from(const SourcesDescription &description);
};

// Página "Fontes de dados": de onde vêm as cartas, coleções e imagens, na
// ordem em que são usadas, com a licença, o endereço e o que cada fonte já
// trouxe para o banco e a biblioteca.
class SourcesPage : public QWidget
{
    Q_OBJECT

public:
    // hasSources false: jogo ainda sem fontes de dados (página vazia)
    explicit SourcesPage(bool hasSources, QWidget *parent = nullptr);

    // "2026-11-30 01:23:45" (UTC, do banco) -> "29/11/2026 22:23" (hora local)
    static QString formatFetchDate(const QString &utc);
    // Número com separador de milhar do idioma do sistema
    static QString formatNumber(int value);

public slots:
    // Pede os números e as pendências de novo (ao abrir a página e ao
    // terminar uma atualização). Página escondida: pede quando aparecer.
    void refresh();
    // Resposta a snapshotRequested
    void showSnapshot(const SourcesSnapshot &snapshot);
    // Enquanto as fontes são consultadas o botão fica desligado
    void setUpdating(bool updating);

signals:
    // "Atualizar": consultar as fontes de novo e completar o que falta
    void updateRequested();
    // Números do momento: a resposta vem em showSnapshot
    void snapshotRequested();

protected:
    void showEvent(QShowEvent *event) override;

private:
    void updatePending();

    bool m_hasSources;
    QTableWidget *m_table;
    QPushButton *m_updateButton;
    QLabel *m_pending;
    QLabel *m_notice;
    QStringList m_lastPending;
    bool m_updating = false;
    bool m_stale = true; // números a pedir quando a página aparecer
};
