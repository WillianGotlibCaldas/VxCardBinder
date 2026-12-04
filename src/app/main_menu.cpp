#include "main_menu.h"

#include "ui/game_emblem.h"
#include "ui/menu_art.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>

namespace {

constexpr QSize kLogoArea(440, 200); // logo do jogo no topo do menu
constexpr qreal kArtOpacity = 0.22;   // fundo discreto: o texto continua legível
constexpr int kHomeIconSize = 28;

// Ícone de casa (telhado, paredes e porta) na cor do texto dos botões
QIcon homeIcon(const QColor &color, qreal devicePixelRatio)
{
    const qreal ratio = qMax(1.0, devicePixelRatio);
    QPixmap pixmap(QSize(kHomeIconSize, kHomeIconSize) * ratio);
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    const qreal s = kHomeIconSize;
    painter.setPen(QPen(color, s * 0.09, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);

    QPainterPath roof;
    roof.moveTo(s * 0.10, s * 0.50);
    roof.lineTo(s * 0.50, s * 0.14);
    roof.lineTo(s * 0.90, s * 0.50);
    painter.drawPath(roof);

    QPainterPath walls;
    walls.moveTo(s * 0.22, s * 0.40);
    walls.lineTo(s * 0.22, s * 0.86);
    walls.lineTo(s * 0.78, s * 0.86);
    walls.lineTo(s * 0.78, s * 0.40);
    painter.drawPath(walls);

    painter.drawRect(QRectF(s * 0.42, s * 0.62, s * 0.16, s * 0.24)); // porta
    return QIcon(pixmap);
}

// Botão grande do menu com a imagem de fundo da área, transparente
class MenuEntryButton : public QPushButton
{
public:
    MenuEntryButton(vx::ui::MenuArt art, const vx::foundation::LibraryInfo &library, QWidget *parent)
        : QPushButton(parent)
        , m_art(art)
        , m_gameId(library.id)
        , m_accent(QColor::fromRgb(library.accentRgb))
    {
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        QPushButton::paintEvent(event);

        // Refeita só quando o tamanho muda
        if (m_cache.deviceIndependentSize().toSize() != size() || m_cache.devicePixelRatio() != devicePixelRatioF())
            m_cache = vx::ui::menuArt(m_art, m_gameId, m_accent, size(), devicePixelRatioF());

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QPainterPath clip;
        clip.addRoundedRect(QRectF(rect()).adjusted(2, 2, -2, -2), 6, 6);
        painter.setClipPath(clip);
        painter.setOpacity(isDown() ? kArtOpacity * 1.5 : (underMouse() ? kArtOpacity * 1.3 : kArtOpacity));
        painter.drawPixmap(0, 0, m_cache);
    }

private:
    vx::ui::MenuArt m_art;
    QString m_gameId;
    QColor m_accent;
    QPixmap m_cache;
};

// Botão grande do menu: título em destaque, uma linha de descrição e o fundo
QPushButton *makeEntry(vx::ui::MenuArt art, const vx::foundation::LibraryInfo &library, const QString &title,
                       const QString &description, QWidget *parent)
{
    auto *button = new MenuEntryButton(art, library, parent);
    button->setObjectName(art == vx::ui::MenuArt::Decks ? QStringLiteral("menuEntryDecks")
                                                        : QStringLiteral("menuEntryCollection"));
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

// Topo do menu: o logo do jogo. Jogo sem logo em arquivo: emblema e nome.
QWidget *makeHeading(const vx::foundation::LibraryInfo &library, QWidget *parent)
{
    auto *heading = new QWidget(parent);
    heading->setObjectName(QStringLiteral("menuHeading"));
    auto *layout = new QVBoxLayout(heading);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    const bool hasLogo = vx::ui::hasLogoFile(library.id);
    auto *logo = new QLabel(heading);
    logo->setObjectName(QStringLiteral("menuLogo"));
    logo->setAlignment(Qt::AlignCenter);
    logo->setToolTip(library.name);
    logo->setPixmap(vx::ui::gameLogo(library.id, library.name, QColor::fromRgb(library.accentRgb),
                                     hasLogo ? kLogoArea : QSize(96, 96), heading->devicePixelRatioF()));
    layout->addWidget(logo);

    if (!hasLogo) {
        auto *name = new QLabel(library.name, heading);
        QFont nameFont = name->font();
        nameFont.setPointSize(nameFont.pointSize() + 14);
        nameFont.setBold(true);
        name->setFont(nameFont);
        name->setAlignment(Qt::AlignCenter);
        layout->addWidget(name);
    }
    return heading;
}

} // namespace

MainMenu::MainMenu(const vx::foundation::LibraryInfo &library, QWidget *parent)
    : QWidget(parent)
{
    QWidget *heading = makeHeading(library, this);

    QPushButton *collection = makeEntry(vx::ui::MenuArt::Collection, library, tr("Coleção"),
                                        tr("Veja as cartas que você tem e edite a sua coleção."), this);
    QPushButton *deck =
        makeEntry(vx::ui::MenuArt::Decks, library, tr("Decks"), tr("Monte e gerencie os seus decks."), this);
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

    // Início: ícone de casa que volta à escolha do cardgame, no canto de cima
    auto *home = new QPushButton(this);
    home->setObjectName(QStringLiteral("homeButton"));
    home->setIcon(homeIcon(home->palette().color(QPalette::ButtonText), home->devicePixelRatioF()));
    home->setIconSize(QSize(kHomeIconSize, kHomeIconSize));
    home->setAccessibleName(tr("Início"));
    home->setFlat(true);
    home->setCursor(Qt::PointingHandCursor);
    home->setToolTip(tr("Voltar à escolha do cardgame"));
    connect(home, &QPushButton::clicked, this, &MainMenu::homeRequested);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(48, 48, 48, 48);
    layout->setSpacing(40);
    layout->addWidget(home, 0, Qt::AlignLeft | Qt::AlignTop);
    layout->addStretch();
    layout->addWidget(heading);
    layout->addLayout(entries);
    layout->addWidget(sources, 0, Qt::AlignHCenter);
    layout->addStretch(2);
}
