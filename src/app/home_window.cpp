#include "home_window.h"

#include "foundation/app_paths.h"
#include "storage/library_stats.h"
#include "ui/game_emblem.h"

#include <QApplication>
#include <QColor>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QScrollArea>
#include <QShowEvent>
#include <QVBoxLayout>

#include <algorithm>

namespace {

constexpr QSize kLogoArea(252, 128); // logo largo em arquivo ou emblema quadrado
constexpr int kMaxColumns = 3; // mais jogos que isso: novas linhas

// Rótulo que não rouba o clique do card
QLabel *makeLabel(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setAlignment(Qt::AlignCenter);
    label->setWordWrap(true);
    label->setAttribute(Qt::WA_TransparentForMouseEvents);
    return label;
}

} // namespace

HomeWindow::HomeWindow(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle(QStringLiteral("VxCardBinder"));
    resize(1100, 720);

    auto *heading = new QLabel(QStringLiteral("VxCardBinder"), this);
    QFont headingFont = heading->font();
    headingFont.setPointSize(headingFont.pointSize() + 16);
    headingFont.setBold(true);
    heading->setFont(headingFont);
    heading->setAlignment(Qt::AlignCenter);

    auto *subtitle = new QLabel(tr("Escolha o cardgame"), this);
    subtitle->setAlignment(Qt::AlignCenter);
    QFont subtitleFont = subtitle->font();
    subtitleFont.setPointSize(subtitleFont.pointSize() + 2);
    subtitle->setFont(subtitleFont);

    // Cards em grade centralizada; a área rola se houver muitos jogos
    auto *cardsHost = new QWidget;
    auto *grid = new QGridLayout(cardsHost);
    grid->setSpacing(32);
    grid->setContentsMargins(16, 16, 16, 16);
    const QList<vx::foundation::LibraryInfo> &games = vx::foundation::libraries();
    const int columns = std::min<int>(kMaxColumns, std::max<qsizetype>(1, games.size()));
    for (int i = 0; i < games.size(); ++i)
        grid->addWidget(createCard(games.at(i)), i / columns, i % columns);

    auto *centered = new QWidget;
    auto *centeredLayout = new QHBoxLayout(centered);
    centeredLayout->setContentsMargins(0, 0, 0, 0);
    centeredLayout->addStretch();
    centeredLayout->addWidget(cardsHost);
    centeredLayout->addStretch();

    auto *scroll = new QScrollArea(this);
    scroll->setWidget(centered);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setAlignment(Qt::AlignCenter);

    auto *version = new QLabel(tr("Versão %1").arg(QApplication::applicationVersion()), this);
    version->setAlignment(Qt::AlignCenter);
    version->setEnabled(false); // texto discreto

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(48, 40, 48, 24);
    layout->setSpacing(12);
    layout->addWidget(heading);
    layout->addWidget(subtitle);
    layout->addSpacing(16);
    layout->addWidget(scroll, 1);
    layout->addWidget(version);
}

QPushButton *HomeWindow::createCard(const vx::foundation::LibraryInfo &info)
{
    const QColor accent = QColor::fromRgb(info.accentRgb);

    auto *card = new QPushButton;
    card->setObjectName(QStringLiteral("gameCard_%1").arg(info.id));
    card->setCursor(Qt::PointingHandCursor);
    card->setFixedSize(300, 380);
    card->setToolTip(tr("Abrir %1").arg(info.name));
    card->setAccessibleName(info.name);
    // Borda na cor do jogo ao passar o mouse ou com foco do teclado
    card->setStyleSheet(QStringLiteral("QPushButton { border: 2px solid palette(mid); border-radius: 16px;"
                                       " background: palette(base); }"
                                       "QPushButton:hover, QPushButton:focus { border: 3px solid %1; }"
                                       "QPushButton:pressed { background: palette(alternate-base); }")
                            .arg(accent.name()));

    auto *logo = new QLabel(card);
    logo->setObjectName(QStringLiteral("gameLogo_%1").arg(info.id));
    logo->setAlignment(Qt::AlignCenter);
    logo->setAttribute(Qt::WA_TransparentForMouseEvents);
    logo->setPixmap(vx::ui::gameLogo(info.id, info.name, accent, kLogoArea, devicePixelRatioF()));

    QLabel *name = makeLabel(info.name, card);
    QFont nameFont = name->font();
    nameFont.setPointSize(nameFont.pointSize() + 8);
    nameFont.setBold(true);
    name->setFont(nameFont);

    // Linha na cor do jogo entre o nome e os números
    auto *rule = new QFrame(card);
    rule->setFixedHeight(3);
    rule->setFixedWidth(80);
    rule->setStyleSheet(QStringLiteral("background: %1; border: none; border-radius: 1px;").arg(accent.name()));
    rule->setAttribute(Qt::WA_TransparentForMouseEvents);

    QLabel *stats = makeLabel(QString(), card);
    stats->setObjectName(QStringLiteral("gameStats_%1").arg(info.id));
    QFont statsFont = stats->font();
    statsFont.setPointSize(statsFont.pointSize() + 1);
    stats->setFont(statsFont);
    m_stats.insert(info.id, stats);

    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(24, 32, 24, 28);
    layout->setSpacing(14);
    layout->addWidget(logo);
    layout->addWidget(name);
    layout->addWidget(rule, 0, Qt::AlignHCenter);
    layout->addWidget(stats);
    layout->addStretch();

    const QString id = info.id;
    connect(card, &QPushButton::clicked, this, [this, id] { emit libraryChosen(id); });
    m_cards.insert(info.id, card);
    return card;
}

QString HomeWindow::statsText(bool exists, int decks, int copies, int distinctCards)
{
    if (!exists)
        return tr("Ainda não aberta");
    const QLocale locale;
    QStringList lines;
    lines << (decks == 1 ? tr("1 deck") : tr("%1 decks").arg(locale.toString(decks)));
    if (copies == 0)
        lines << tr("Nenhuma carta na coleção");
    else if (copies == 1)
        lines << tr("1 carta na coleção");
    else if (copies == distinctCards)
        lines << tr("%1 cartas na coleção").arg(locale.toString(copies));
    else
        lines << tr("%1 cartas na coleção\n(%2 diferentes)").arg(locale.toString(copies), locale.toString(distinctCards));
    return lines.join(QLatin1Char('\n'));
}

void HomeWindow::refresh()
{
    for (auto it = m_stats.cbegin(); it != m_stats.cend(); ++it) {
        const vx::storage::LibraryStats stats =
            vx::storage::readLibraryStats(vx::foundation::databaseFilePath(it.key()));
        it.value()->setText(statsText(stats.exists, stats.decks, stats.ownedCopies, stats.ownedCards));
    }
}

void HomeWindow::focusLibrary(const QString &libraryId)
{
    if (QPushButton *button = m_cards.value(libraryId)) {
        button->setFocus();
    }
}

void HomeWindow::showEvent(QShowEvent *event)
{
    // Voltando de uma biblioteca, os números podem ter mudado
    refresh();
    QWidget::showEvent(event);
}
