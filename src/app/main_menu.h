#pragma once

#include <QWidget>

// Menu principal: tela inicial com as duas áreas do aplicativo,
// "Coleção" (as cartas do catálogo) e "Deck", e o acesso às fontes de dados.
class MainMenu : public QWidget
{
    Q_OBJECT

public:
    explicit MainMenu(QWidget *parent = nullptr);

signals:
    void collectionRequested();
    void deckRequested();
    void sourcesRequested();
};
