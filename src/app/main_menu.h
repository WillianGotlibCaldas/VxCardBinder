#pragma once

#include <QWidget>

// Menu principal: tela inicial com as duas áreas do aplicativo, "Decks" e
// "Coleção" (abre em "Minha coleção"), e o acesso às fontes de dados.
class MainMenu : public QWidget
{
    Q_OBJECT

public:
    explicit MainMenu(QWidget *parent = nullptr);

signals:
    void collectionRequested();
    void deckRequested();
    void sourcesRequested();
    // Volta para a tela inicial, com os cards de cada cardgame
    void homeRequested();
};
