#pragma once

#include <QDialog>
#include <QList>
#include <QString>

// Uma versão do CHANGELOG.md: "## 1.0.0" seguido dos itens em Markdown
struct ChangelogEntry
{
    QString version;
    QString body;
};

// Versões do CHANGELOG, da mais nova para a mais antiga (ordem do arquivo).
// Texto antes da primeira "## " (título do arquivo) é ignorado.
QList<ChangelogEntry> parseChangelog(const QString &markdown);

// CHANGELOG.md embutido no programa (recurso :/vx/CHANGELOG.md)
QList<ChangelogEntry> builtInChangelog();

// Janela de Novidades: o que mudou na versão atual e, abaixo, as versões
// anteriores. Aparece sozinha na primeira abertura depois de uma
// atualização e a qualquer momento por Ajuda > Novidades.
class WhatsNewDialog : public QDialog
{
    Q_OBJECT

public:
    explicit WhatsNewDialog(const QList<ChangelogEntry> &entries, const QString &currentVersion,
                            QWidget *parent = nullptr);

    // Ajuda > Novidades: abre a janela com o CHANGELOG embutido
    static void showFor(QWidget *parent);

    // Abertura do programa: se a versão mudou desde a última vez que a
    // janela foi vista, mostra e grava a versão atual. true = mostrou.
    static bool showIfUpdated(QWidget *parent);

    // A versão é diferente da última vista (ou nunca foi vista)
    static bool isNewVersion(const QString &currentVersion);
    static void markSeen(const QString &version);

    // Markdown mostrado: a versão atual em destaque, depois as anteriores
    static QString renderMarkdown(const QList<ChangelogEntry> &entries, const QString &currentVersion);
};

// Ajuda > Sobre o VxCardBinder: versão, ícone e o que o programa faz
void showAboutDialog(QWidget *parent);
