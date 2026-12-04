#pragma once

#include "foundation/libraries.h"

#include <QHash>
#include <QPixmap>
#include <QWidget>

class QLabel;
class QPushButton;

// Tela inicial do programa: um card grande por cardgame (logo, nome e os
// números da coleção do usuário). Clicar num card abre a biblioteca do jogo.
// Os cards saem da lista de bibliotecas (foundation/libraries.h): um jogo
// novo aparece aqui sem mudar esta tela.
class HomeWindow : public QWidget
{
    Q_OBJECT

public:
    explicit HomeWindow(QWidget *parent = nullptr);

    // Relê os números de cada biblioteca (decks e cartas da coleção).
    void refresh();
    // Card que recebe o foco (Enter abre): o da última biblioteca usada.
    void focusLibrary(const QString &libraryId);

    QPushButton *card(const QString &libraryId) const { return m_cards.value(libraryId); }

    // "Decks: 3" / "Cartas na coleção: 1.204 (380 diferentes)"; base ainda
    // não criada: "Ainda não aberta". Uma linha por item.
    static QString statsText(bool exists, int decks, int copies, int distinctCards);

signals:
    void libraryChosen(const QString &libraryId);

protected:
    void showEvent(QShowEvent *event) override;
    // Fundo com a arte da marca (degradê escuro, faixas laranja, cartas)
    void paintEvent(QPaintEvent *event) override;

private:
    QPushButton *createCard(const vx::foundation::LibraryInfo &info);

    QPixmap m_background; // refeito quando a janela muda de tamanho

    QHash<QString, QPushButton *> m_cards;
    QHash<QString, QLabel *> m_stats;
};
