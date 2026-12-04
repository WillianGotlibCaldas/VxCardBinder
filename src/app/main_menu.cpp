#include "main_menu.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace {

// Botão grande do menu: título em destaque e uma linha de descrição
QPushButton *makeEntry(const QString &title, const QString &description, QWidget *parent)
{
    auto *button = new QPushButton(parent);
    button->setObjectName(QStringLiteral("menuEntry"));
    button->setCursor(Qt::PointingHandCursor);
    button->setMinimumSize(280, 180);
    button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    button->setMaximumSize(420, 260);

    auto *layout = new QVBoxLayout(button);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(8);

    auto *titleLabel = new QLabel(title, button);
    QFont titleFont = titleLabel->font();
    titleFont.setPointSize(titleFont.pointSize() + 10);
    titleFont.setBold(true);
    titleLabel->setFont(titleFont);
    titleLabel->setAlignment(Qt::AlignCenter);

    auto *descriptionLabel = new QLabel(description, button);
    descriptionLabel->setAlignment(Qt::AlignCenter);
    descriptionLabel->setWordWrap(true);

    // Os rótulos não roubam o clique do botão
    titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    descriptionLabel->setAttribute(Qt::WA_TransparentForMouseEvents);

    layout->addStretch();
    layout->addWidget(titleLabel);
    layout->addWidget(descriptionLabel);
    layout->addStretch();
    return button;
}

} // namespace

MainMenu::MainMenu(QWidget *parent)
    : QWidget(parent)
{
    auto *heading = new QLabel(QStringLiteral("VxCardBinder"), this);
    QFont headingFont = heading->font();
    headingFont.setPointSize(headingFont.pointSize() + 16);
    headingFont.setBold(true);
    heading->setFont(headingFont);
    heading->setAlignment(Qt::AlignCenter);

    QPushButton *collection = makeEntry(tr("Coleção"), tr("Veja as cartas que você tem e edite a sua coleção."), this);
    QPushButton *deck = makeEntry(tr("Decks"), tr("Monte e gerencie os seus decks."), this);
    connect(collection, &QPushButton::clicked, this, &MainMenu::collectionRequested);
    connect(deck, &QPushButton::clicked, this, &MainMenu::deckRequested);

    // Fontes de dados: link discreto abaixo das áreas
    auto *sources = new QPushButton(tr("Fontes de dados"), this);
    sources->setFlat(true);
    sources->setCursor(Qt::PointingHandCursor);
    sources->setToolTip(tr("De onde vêm as cartas, coleções e imagens"));
    connect(sources, &QPushButton::clicked, this, &MainMenu::sourcesRequested);

    auto *entries = new QHBoxLayout;
    entries->setSpacing(32);
    entries->addStretch();
    entries->addWidget(deck);
    entries->addWidget(collection);
    entries->addStretch();

    // Início: volta à escolha do cardgame, no canto de cima
    auto *home = new QPushButton(tr("‹ Início"), this);
    home->setObjectName(QStringLiteral("homeButton"));
    home->setFlat(true);
    home->setCursor(Qt::PointingHandCursor);
    home->setToolTip(tr("Voltar à escolha do cardgame"));
    connect(home, &QPushButton::clicked, this, &MainMenu::homeRequested);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(48, 48, 48, 48);
    layout->setSpacing(48);
    layout->addWidget(home, 0, Qt::AlignLeft | Qt::AlignTop);
    layout->addStretch();
    layout->addWidget(heading);
    layout->addLayout(entries);
    layout->addWidget(sources, 0, Qt::AlignHCenter);
    layout->addStretch(2);
}
