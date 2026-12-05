#include "home_window.h"

#include "help_dialogs.h"

#include "foundation/app_paths.h"
#include "library_database.h"
#include "storage/library_stats.h"
#include "ui/game_emblem.h"

#include <QApplication>
#include <QColor>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QLocale>
#include <QPainter>
#include <QPushButton>
#include <QRadialGradient>
#include <QScrollArea>
#include <QShowEvent>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {

constexpr QSize kLogoArea(252, 128); // logo largo em arquivo ou emblema quadrado
constexpr int kMaxColumns = 3; // mais jogos que isso: novas linhas
constexpr int kAppLogoWidth = 520; // logo do VxCardBinder no topo
const QColor kGlow(255, 130, 30);  // laranja da marca

// Verso de carta só no contorno, girado, para os cantos do fundo
void paintCardOutline(QPainter &painter, const QPointF &center, const QSizeF &size, qreal angle, const QColor &edge)
{
    painter.save();
    painter.translate(center);
    painter.rotate(angle);
    const QRectF card(-size.width() / 2, -size.height() / 2, size.width(), size.height());
    const qreal radius = size.width() * 0.07;
    painter.setBrush(QColor(255, 255, 255, 6));
    painter.setPen(QPen(edge, 2));
    painter.drawRoundedRect(card, radius, radius);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(255, 255, 255, 18), 1.5));
    const qreal inset = size.width() * 0.07;
    painter.drawRoundedRect(card.adjusted(inset, inset, -inset, -inset), radius * 0.7, radius * 0.7);
    painter.restore();
}

// Faixa diagonal com brilho: várias linhas largas e fracas sob uma fina e forte
void paintGlowStreak(QPainter &painter, const QPointF &from, const QPointF &to, qreal strength)
{
    for (const auto &[width, alpha] : {std::pair{28.0, 10}, std::pair{14.0, 22}, std::pair{6.0, 60}, std::pair{2.0, 200}}) {
        QColor color = kGlow;
        color.setAlpha(int(alpha * strength));
        painter.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(from, to);
    }
}

// Fundo da tela inicial, inspirado na arte da marca: preto em degradê,
// faixas laranja na diagonal e contornos de cartas nos cantos
QPixmap paintHomeBackground(const QSize &size, qreal ratio)
{
    QPixmap pixmap(size * ratio);
    pixmap.setDevicePixelRatio(ratio);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box(QPointF(0, 0), QSizeF(size));
    const qreal w = box.width();
    const qreal h = box.height();

    QLinearGradient base(box.topRight(), box.bottomLeft());
    base.setColorAt(0, QColor(30, 30, 34));
    base.setColorAt(0.55, QColor(12, 12, 14));
    base.setColorAt(1, QColor(6, 6, 7));
    painter.fillRect(box, base);

    // Clarão laranja no canto de baixo à esquerda
    QRadialGradient warm(QPointF(0, h), qMax(w, h) * 0.55);
    QColor warmColor = kGlow;
    warmColor.setAlpha(70);
    warm.setColorAt(0, warmColor);
    warm.setColorAt(1, Qt::transparent);
    painter.fillRect(box, warm);

    // Faixas na diagonal (sobem da esquerda para a direita)
    paintGlowStreak(painter, QPointF(-w * 0.05, h * 0.78), QPointF(w * 0.42, -h * 0.05), 1.0);
    paintGlowStreak(painter, QPointF(-w * 0.05, h * 1.02), QPointF(w * 0.30, h * 0.62), 0.6);
    paintGlowStreak(painter, QPointF(w * 0.70, h * 1.05), QPointF(w * 1.05, h * 0.55), 0.35);

    // Cartas nos cantos: duas no alto à esquerda, três embaixo à direita
    const QSizeF card(h * 0.30, h * 0.42);
    const QColor edge(255, 255, 255, 30);
    QColor hot = kGlow;
    hot.setAlpha(120);
    paintCardOutline(painter, QPointF(w * 0.06, h * 0.16), card, -18, edge);
    paintCardOutline(painter, QPointF(w * 0.13, h * 0.12), card, -10, edge);
    paintCardOutline(painter, QPointF(w * 0.78, h * 0.92), card, 12, edge);
    paintCardOutline(painter, QPointF(w * 0.86, h * 0.88), card, 8, edge);
    paintCardOutline(painter, QPointF(w * 0.95, h * 0.84), card, 4, hot);
    return pixmap;
}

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

    // Logo do VxCardBinder no lugar do título; sem o recurso, o nome em texto
    auto *heading = new QLabel(this);
    heading->setObjectName(QStringLiteral("appLogo"));
    heading->setAlignment(Qt::AlignCenter);
    heading->setAccessibleName(QStringLiteral("VxCardBinder"));
    const QPixmap logo(QStringLiteral(":/vx/branding/app_logo.png"));
    if (!logo.isNull()) {
        QPixmap scaled = logo.scaledToWidth(qRound(kAppLogoWidth * devicePixelRatioF()), Qt::SmoothTransformation);
        scaled.setDevicePixelRatio(devicePixelRatioF());
        heading->setPixmap(scaled);
    } else {
        heading->setText(QStringLiteral("VxCardBinder"));
        QFont headingFont = heading->font();
        headingFont.setPointSize(headingFont.pointSize() + 16);
        headingFont.setBold(true);
        heading->setFont(headingFont);
    }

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
    // A área dos cards deixa ver o fundo da janela
    scroll->viewport()->setAutoFillBackground(false);
    centered->setAutoFillBackground(false);

    // Rodapé: versão discreta e os links de Ajuda (a tela inicial não tem menu)
    auto *version = new QLabel(tr("Versão %1").arg(QApplication::applicationVersion()), this);
    version->setEnabled(false); // texto discreto
    auto *whatsNew = new QPushButton(tr("Novidades"), this);
    whatsNew->setObjectName(QStringLiteral("whatsNewLink"));
    whatsNew->setFlat(true);
    whatsNew->setCursor(Qt::PointingHandCursor);
    connect(whatsNew, &QPushButton::clicked, this, [this] { WhatsNewDialog::showFor(this); });
    auto *about = new QPushButton(tr("Sobre"), this);
    about->setFlat(true);
    about->setCursor(Qt::PointingHandCursor);
    connect(about, &QPushButton::clicked, this, [this] { showAboutDialog(this); });

    auto *footer = new QHBoxLayout;
    footer->addStretch();
    footer->addWidget(version);
    footer->addSpacing(12);
    footer->addWidget(whatsNew);
    footer->addWidget(about);
    footer->addStretch();

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(48, 40, 48, 24);
    layout->setSpacing(12);
    layout->addWidget(heading);
    layout->addWidget(subtitle);
    layout->addSpacing(16);
    layout->addWidget(scroll, 1);
    layout->addLayout(footer);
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
    // Fundo escuro levemente transparente sobre a arte da janela
    card->setStyleSheet(QStringLiteral("QPushButton { border: 2px solid rgba(255, 255, 255, 40); border-radius: 16px;"
                                       " background: rgba(24, 24, 28, 215); }"
                                       "QPushButton:hover, QPushButton:focus { border: 3px solid %1; }"
                                       "QPushButton:pressed { background: rgba(40, 40, 46, 230); }")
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
            vx::storage::readLibraryStats(userDataFile(it.key()));
        it.value()->setText(statsText(stats.exists, stats.decks, stats.ownedCopies, stats.ownedCards));
    }
}

void HomeWindow::focusLibrary(const QString &libraryId)
{
    if (QPushButton *button = m_cards.value(libraryId)) {
        button->setFocus();
    }
}

void HomeWindow::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    // Refeito só quando o tamanho (ou a escala da tela) muda
    if (m_background.deviceIndependentSize().toSize() != size() || m_background.devicePixelRatio() != devicePixelRatioF())
        m_background = paintHomeBackground(size(), devicePixelRatioF());
    QPainter painter(this);
    painter.drawPixmap(0, 0, m_background);
}

void HomeWindow::showEvent(QShowEvent *event)
{
    // Voltando de uma biblioteca, os números podem ter mudado
    refresh();
    QWidget::showEvent(event);
}
