#pragma once

#include "foundation/libraries.h"

#include <QWidget>

// Menu principal de um cardgame: logo do jogo no topo, as duas áreas do
// aplicativo, "Decks" e "Coleção" (abre em "Minha coleção"), cada uma com
// imagem de fundo, e o acesso às fontes de dados.
class MainMenu : public QWidget
{
    Q_OBJECT

public:
    explicit MainMenu(const vx::foundation::LibraryInfo &library, QWidget *parent = nullptr);

signals:
    void collectionRequested();
    void deckRequested();
    void sourcesRequested();
    // Volta para a tela inicial, com os cards de cada cardgame
    void homeRequested();
};
