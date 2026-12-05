#include "ui/type_icon.h"

#include "ui/image_cache.h"

#include <QCoreApplication>
#include <QFont>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPolygonF>
#include <QtMath>

#include <functional>
#include <iterator>

namespace vx::ui {

namespace {

using domain::ElementType;
using Kind = DeckCardProxy::KindFilter;

// Glifo desenhado numa caixa 1x1 (o pintor já vem escalado)
using Glyph = std::function<void(QPainter &, const QColor &glyph, const QColor &background)>;

QString tr(const char *text)
{
    return QCoreApplication::translate("TypeIcon", text);
}

QPainterPath starPath(QPointF c, qreal outer, qreal inner, int points)
{
    QPainterPath path;
    for (int i = 0; i < points * 2; ++i) {
        const qreal r = (i % 2 == 0) ? outer : inner;
        const qreal a = qDegreesToRadians(-90.0 + i * 180.0 / points);
        const QPointF p(c.x() + r * qCos(a), c.y() + r * qSin(a));
        i == 0 ? path.moveTo(p) : path.lineTo(p);
    }
    path.closeSubpath();
    return path;
}

void fill(QPainter &p, const QPainterPath &path, const QColor &color)
{
    p.fillPath(path, color);
}

void stroke(QPainter &p, const QPainterPath &path, const QColor &color, qreal width)
{
    QPen pen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.strokePath(path, pen);
}

void text(QPainter &p, const QString &label, const QColor &color, qreal size)
{
    // Texto em coordenadas 1x1 sai serrilhado: desenha numa escala 100x
    p.save();
    p.scale(0.01, 0.01);
    QFont font;
    font.setBold(true);
    font.setPixelSize(qRound(size * 100));
    p.setFont(font);
    p.setPen(color);
    p.drawText(QRectF(0, 0, 100, 100), Qt::AlignCenter, label);
    p.restore();
}

// --- Tipos elementais -------------------------------------------------------

void leaf(QPainter &p, const QColor &g, const QColor &bg)
{
    QPainterPath path;
    path.moveTo(0.24, 0.78);
    path.cubicTo(0.18, 0.36, 0.48, 0.20, 0.80, 0.20);
    path.cubicTo(0.82, 0.52, 0.62, 0.82, 0.24, 0.78);
    fill(p, path, g);
    QPainterPath vein;
    vein.moveTo(0.30, 0.72);
    vein.lineTo(0.66, 0.36);
    stroke(p, vein, bg, 0.05);
}

void flame(QPainter &p, const QColor &g, const QColor &)
{
    QPainterPath path;
    path.moveTo(0.52, 0.14);
    path.cubicTo(0.64, 0.32, 0.80, 0.44, 0.76, 0.62);
    path.cubicTo(0.73, 0.79, 0.62, 0.86, 0.50, 0.86);
    path.cubicTo(0.36, 0.86, 0.24, 0.76, 0.25, 0.60);
    path.cubicTo(0.26, 0.48, 0.34, 0.42, 0.37, 0.31);
    path.cubicTo(0.44, 0.40, 0.46, 0.47, 0.49, 0.50);
    path.cubicTo(0.53, 0.38, 0.49, 0.25, 0.52, 0.14);
    fill(p, path, g);
}

void drop(QPainter &p, const QColor &g, const QColor &)
{
    QPainterPath path;
    path.moveTo(0.50, 0.14);
    path.cubicTo(0.58, 0.32, 0.74, 0.47, 0.74, 0.62);
    path.cubicTo(0.74, 0.76, 0.63, 0.86, 0.50, 0.86);
    path.cubicTo(0.37, 0.86, 0.26, 0.76, 0.26, 0.62);
    path.cubicTo(0.26, 0.47, 0.42, 0.32, 0.50, 0.14);
    fill(p, path, g);
}

void bolt(QPainter &p, const QColor &g, const QColor &)
{
    QPainterPath path;
    path.addPolygon(QPolygonF({{0.57, 0.12}, {0.27, 0.55}, {0.47, 0.55}, {0.40, 0.88},
                               {0.73, 0.42}, {0.53, 0.42}, {0.63, 0.12}}));
    path.closeSubpath();
    fill(p, path, g);
}

void eye(QPainter &p, const QColor &g, const QColor &bg)
{
    QPainterPath path;
    path.moveTo(0.14, 0.50);
    path.quadTo(0.50, 0.14, 0.86, 0.50);
    path.quadTo(0.50, 0.86, 0.14, 0.50);
    fill(p, path, g);
    QPainterPath pupil;
    pupil.addEllipse(QPointF(0.50, 0.50), 0.12, 0.12);
    fill(p, pupil, bg);
}

void fist(QPainter &p, const QColor &g, const QColor &bg)
{
    QPainterPath path;
    path.addRoundedRect(QRectF(0.27, 0.28, 0.46, 0.44), 0.09, 0.09);
    fill(p, path, g);
    QPainterPath lines;
    for (qreal x : {0.385, 0.500, 0.615}) {
        lines.moveTo(x, 0.30);
        lines.lineTo(x, 0.47);
    }
    lines.moveTo(0.29, 0.55);
    lines.lineTo(0.56, 0.55);
    stroke(p, lines, bg, 0.045);
}

void moon(QPainter &p, const QColor &g, const QColor &)
{
    QPainterPath outer;
    outer.addEllipse(QPointF(0.50, 0.50), 0.32, 0.32);
    QPainterPath cut;
    cut.addEllipse(QPointF(0.64, 0.40), 0.27, 0.27);
    fill(p, outer.subtracted(cut), g);
}

void nut(QPainter &p, const QColor &g, const QColor &)
{
    QPolygonF hexagon;
    for (int i = 0; i < 6; ++i) {
        const qreal a = qDegreesToRadians(i * 60.0);
        hexagon << QPointF(0.50 + 0.33 * qCos(a), 0.50 + 0.33 * qSin(a));
    }
    QPainterPath path;
    path.addPolygon(hexagon);
    path.closeSubpath();
    QPainterPath hole;
    hole.addEllipse(QPointF(0.50, 0.50), 0.13, 0.13);
    fill(p, path.subtracted(hole), g);
}

void sparkle(QPainter &p, const QColor &g, const QColor &)
{
    fill(p, starPath({0.50, 0.50}, 0.36, 0.11, 4), g);
}

void claws(QPainter &p, const QColor &g, const QColor &)
{
    QPainterPath path;
    for (qreal dx : {0.0, 0.16, 0.32}) {
        path.moveTo(0.26 + dx, 0.76);
        path.lineTo(0.42 + dx, 0.24);
    }
    stroke(p, path, g, 0.09);
}

void star(QPainter &p, const QColor &g, const QColor &)
{
    fill(p, starPath({0.50, 0.53}, 0.34, 0.15, 5), g);
}

// --- Grupos da carta --------------------------------------------------------

void ball(QPainter &p, const QColor &g, const QColor &bg)
{
    QPainterPath ring;
    ring.addEllipse(QPointF(0.50, 0.50), 0.29, 0.29);
    ring.moveTo(0.21, 0.50);
    ring.lineTo(0.79, 0.50);
    stroke(p, ring, g, 0.08);
    QPainterPath center;
    center.addEllipse(QPointF(0.50, 0.50), 0.10, 0.10);
    fill(p, center, bg);
    stroke(p, center, g, 0.07);
}

void person(QPainter &p, const QColor &g, const QColor &)
{
    QPainterPath path;
    path.addEllipse(QPointF(0.50, 0.34), 0.13, 0.13);
    path.moveTo(0.23, 0.82);
    path.cubicTo(0.23, 0.52, 0.77, 0.52, 0.77, 0.82);
    path.closeSubpath();
    fill(p, path, g);
}

void pill(QPainter &p, const QColor &g, const QColor &bg)
{
    p.save();
    p.translate(0.50, 0.50);
    p.rotate(-45);
    QPainterPath path;
    path.addRoundedRect(QRectF(-0.33, -0.13, 0.66, 0.26), 0.13, 0.13);
    fill(p, path, g);
    QPainterPath split;
    split.moveTo(0.0, -0.13);
    split.lineTo(0.0, 0.13);
    stroke(p, split, bg, 0.05);
    p.restore();
}

void hammer(QPainter &p, const QColor &g, const QColor &)
{
    QPainterPath path;
    path.addRoundedRect(QRectF(0.22, 0.20, 0.56, 0.20), 0.04, 0.04);
    path.addRoundedRect(QRectF(0.44, 0.38, 0.12, 0.44), 0.04, 0.04);
    fill(p, path.simplified(), g);
}

void building(QPainter &p, const QColor &g, const QColor &)
{
    QPainterPath path;
    path.addPolygon(QPolygonF({{0.16, 0.40}, {0.50, 0.17}, {0.84, 0.40}}));
    path.closeSubpath();
    for (qreal x : {0.24, 0.45, 0.66})
        path.addRect(QRectF(x, 0.45, 0.10, 0.28));
    path.addRect(QRectF(0.18, 0.75, 0.64, 0.08));
    fill(p, path.simplified(), g);
}

void energy(QPainter &p, const QColor &g, const QColor &)
{
    QPainterPath ring;
    ring.addEllipse(QPointF(0.50, 0.50), 0.27, 0.27);
    stroke(p, ring, g, 0.09);
    QPainterPath dot;
    dot.addEllipse(QPointF(0.50, 0.50), 0.10, 0.10);
    fill(p, dot, g);
}

QPixmap render(int size, bool round, const QColor &background, const QColor &glyph, const Glyph &draw)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.scale(size, size);
    QPainterPath shape;
    const QRectF box(0.04, 0.04, 0.92, 0.92);
    if (round)
        shape.addEllipse(box);
    else
        shape.addRoundedRect(box, 0.22, 0.22);
    p.fillPath(shape, background);
    p.strokePath(shape, QPen(background.darker(130), 0.04));
    draw(p, glyph, background);
    return pixmap;
}

QIcon makeIcon(bool round, const QColor &background, const QColor &glyph, const Glyph &draw)
{
    QIcon icon;
    for (int size : {16, 24, 32, 48, 64})
        icon.addPixmap(render(size, round, background, glyph, draw));
    return icon;
}

// Glifo de uma letra (cores e grupos de Magic)
Glyph letter(const char *glyph, qreal size = 0.6)
{
    const QString label = QString::fromLatin1(glyph);
    return [label, size](QPainter &p, const QColor &g, const QColor &) { text(p, label, g, size); };
}

struct ElementInfo
{
    const char *name;
    QColor color;
    bool darkGlyph;
    Glyph glyph;
};

const ElementInfo &elementInfo(ElementType element)
{
    static const ElementInfo table[domain::kElementTypeCount] = {
        {QT_TRANSLATE_NOOP("TypeIcon", "Planta"), QColor(0x3F, 0xA3, 0x4D), false, leaf},
        {QT_TRANSLATE_NOOP("TypeIcon", "Fogo"), QColor(0xE4, 0x57, 0x2E), false, flame},
        {QT_TRANSLATE_NOOP("TypeIcon", "Água"), QColor(0x2F, 0x8F, 0xD8), false, drop},
        {QT_TRANSLATE_NOOP("TypeIcon", "Elétrico"), QColor(0xF2, 0xC5, 0x11), true, bolt},
        {QT_TRANSLATE_NOOP("TypeIcon", "Psíquico"), QColor(0x9B, 0x59, 0xB6), false, eye},
        {QT_TRANSLATE_NOOP("TypeIcon", "Lutador"), QColor(0xB8, 0x67, 0x34), false, fist},
        {QT_TRANSLATE_NOOP("TypeIcon", "Sombrio"), QColor(0x2F, 0x3B, 0x45), false, moon},
        {QT_TRANSLATE_NOOP("TypeIcon", "Metal"), QColor(0x8E, 0x9A, 0xA6), false, nut},
        {QT_TRANSLATE_NOOP("TypeIcon", "Fada"), QColor(0xE4, 0x6F, 0xA8), false, sparkle},
        {QT_TRANSLATE_NOOP("TypeIcon", "Dragão"), QColor(0xA8, 0x8A, 0x2C), false, claws},
        {QT_TRANSLATE_NOOP("TypeIcon", "Incolor"), QColor(0xDA, 0xDA, 0xDA), true, star},
        // Magic: círculo na cor com a letra (desenho próprio, não o símbolo oficial)
        {QT_TRANSLATE_NOOP("TypeIcon", "Branco"), QColor(0xF3, 0xEC, 0xCF), true, letter("W")},
        {QT_TRANSLATE_NOOP("TypeIcon", "Azul"), QColor(0x2F, 0x7F, 0xC8), false, letter("U")},
        {QT_TRANSLATE_NOOP("TypeIcon", "Preto"), QColor(0x3A, 0x34, 0x38), false, letter("B")},
        {QT_TRANSLATE_NOOP("TypeIcon", "Vermelho"), QColor(0xD3, 0x45, 0x2F), false, letter("R")},
        {QT_TRANSLATE_NOOP("TypeIcon", "Verde"), QColor(0x2E, 0x8B, 0x4E), false, letter("G")},
    };
    return table[int(element)];
}

struct KindInfo
{
    const char *name;
    QColor color;
    Glyph glyph;
};

KindInfo kindInfo(Kind kind)
{
    const QColor pokemon(0xD6, 0x45, 0x41);
    const QColor trainer(0x3D, 0x7D, 0xCA);
    switch (kind) {
    case Kind::Pokemon:
        return {QT_TRANSLATE_NOOP("TypeIcon", "Pokémon"), pokemon, ball};
    case Kind::BasicPokemon:
        return {QT_TRANSLATE_NOOP("TypeIcon", "Pokémon Básicos"), pokemon,
                [](QPainter &p, const QColor &g, const QColor &) { text(p, QStringLiteral("B"), g, 0.62); }};
    case Kind::Trainer:
        return {QT_TRANSLATE_NOOP("TypeIcon", "Treinadores"), trainer,
                [](QPainter &p, const QColor &g, const QColor &) { text(p, QStringLiteral("T"), g, 0.62); }};
    case Kind::Supporter:
        return {QT_TRANSLATE_NOOP("TypeIcon", "Apoiadores"), trainer, person};
    case Kind::Item:
        return {QT_TRANSLATE_NOOP("TypeIcon", "Itens"), trainer, pill};
    case Kind::Tool:
        return {QT_TRANSLATE_NOOP("TypeIcon", "Ferramentas"), trainer, hammer};
    case Kind::Stadium:
        return {QT_TRANSLATE_NOOP("TypeIcon", "Ginásios (Estádios)"), QColor(0x2E, 0x9E, 0x5B), building};
    case Kind::AceSpec:
        return {QT_TRANSLATE_NOOP("TypeIcon", "ACE SPEC"), QColor(0x8E, 0x44, 0xAD),
                [](QPainter &p, const QColor &g, const QColor &) { text(p, QStringLiteral("ACE"), g, 0.34); }};
    case Kind::Creature:
        return {QT_TRANSLATE_NOOP("TypeIcon", "Criaturas"), QColor(0xB0, 0x5A, 0x2C), letter("C")};
    case Kind::Planeswalker:
        return {QT_TRANSLATE_NOOP("TypeIcon", "Planeswalkers e Batalhas"), QColor(0x7A, 0x4E, 0xA8), letter("PW", 0.42)};
    case Kind::Instant:
        return {QT_TRANSLATE_NOOP("TypeIcon", "Mágicas Instantâneas"), QColor(0x2F, 0x7F, 0xC8), letter("I")};
    case Kind::Sorcery:
        return {QT_TRANSLATE_NOOP("TypeIcon", "Feitiços"), QColor(0xC0, 0x39, 0x2B), letter("F")};
    case Kind::Artifact:
        return {QT_TRANSLATE_NOOP("TypeIcon", "Artefatos"), QColor(0x7F, 0x8C, 0x8D), letter("A")};
    case Kind::Enchantment:
        return {QT_TRANSLATE_NOOP("TypeIcon", "Encantamentos"), QColor(0x16, 0xA0, 0x85), letter("E")};
    case Kind::Land:
        return {QT_TRANSLATE_NOOP("TypeIcon", "Terrenos"), QColor(0x8B, 0x6B, 0x3D), letter("T")};
    case Kind::Energy:
        break;
    }
    return {QT_TRANSLATE_NOOP("TypeIcon", "Energias"), QColor(0xE8, 0xB9, 0x0C), energy};
}

} // namespace

QColor elementColor(ElementType element)
{
    return elementInfo(element).color;
}

QString elementName(ElementType element)
{
    return tr(elementInfo(element).name);
}

// Pokémon: símbolos de tipo em PNG nos recursos (games/pokemon/types/),
// na mesma ordem dos tipos em elementInfo. Vazio = desenho próprio.
static QString pokemonTypeResource(ElementType element)
{
    static const char *const files[] = {"planta",  "fogo",  "agua", "eletrico", "psiquico", "lutador",
                                        "sombrio", "metal", "fada", "dragao",   "incolor"};
    const int index = int(element);
    if (index < 0 || index >= int(std::size(files)))
        return {};
    return QStringLiteral(":/vx/games/pokemon/types/%1.png").arg(QLatin1String(files[index]));
}

QIcon elementIcon(ElementType element)
{
    const QPixmap symbol(pokemonTypeResource(element));
    if (!symbol.isNull()) {
        QIcon icon;
        for (int size : {16, 22, 24, 32, 48, 64})
            icon.addPixmap(symbol.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        return icon;
    }
    const ElementInfo &info = elementInfo(element);
    return makeIcon(true, info.color, info.darkGlyph ? QColor(0x33, 0x33, 0x33) : QColor(Qt::white), info.glyph);
}

QString kindFilterName(Kind kind)
{
    return tr(kindInfo(kind).name);
}

QIcon kindFilterIcon(Kind kind)
{
    const KindInfo info = kindInfo(kind);
    // Glifo preto sobre a cor do grupo, como os ícones de tipo do Pokémon
    return makeIcon(false, info.color, QColor(Qt::black), info.glyph);
}

QString magicSymbolUrl(ElementType element)
{
    const char *code = nullptr;
    switch (element) {
    case ElementType::White:
        code = "W";
        break;
    case ElementType::Blue:
        code = "U";
        break;
    case ElementType::Black:
        code = "B";
        break;
    case ElementType::Red:
        code = "R";
        break;
    case ElementType::Green:
        code = "G";
        break;
    case ElementType::Colorless:
        code = "C";
        break;
    default:
        return {};
    }
    return QStringLiteral("https://svgs.scryfall.io/card-symbols/%1.svg").arg(QLatin1String(code));
}

QString magicSymbolUrl(Kind kind)
{
    const char *name = nullptr;
    switch (kind) {
    case Kind::Creature:
        name = "creature";
        break;
    case Kind::Planeswalker:
        name = "planeswalker";
        break;
    case Kind::Instant:
        name = "instant";
        break;
    case Kind::Sorcery:
        name = "sorcery";
        break;
    case Kind::Artifact:
        name = "artifact";
        break;
    case Kind::Enchantment:
        name = "enchantment";
        break;
    case Kind::Land:
        name = "land";
        break;
    default:
        return {};
    }
    return QStringLiteral("https://raw.githubusercontent.com/andrewgioia/mana/master/svg/%1.svg")
        .arg(QLatin1String(name));
}

QIcon elementIcon(ElementType element, ImageCache *images)
{
    const QString url = magicSymbolUrl(element);
    if (!images || url.isEmpty())
        return elementIcon(element);
    const QPixmap symbol = images->setSymbol(url);
    if (symbol.isNull())
        return elementIcon(element);
    // Símbolo de mana já é o círculo colorido
    QIcon icon;
    for (int size : {16, 22, 32, 48})
        icon.addPixmap(symbol.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    return icon;
}

QIcon kindFilterIcon(Kind kind, ImageCache *images)
{
    const QString url = magicSymbolUrl(kind);
    if (!images || url.isEmpty())
        return kindFilterIcon(kind);
    const QPixmap symbol = images->setSymbol(url);
    if (symbol.isNull())
        return kindFilterIcon(kind);
    // Glifo do tipo em preto sobre o quadrado num tom claro da cor do grupo,
    // no mesmo estilo dos símbolos de mana usados nos filtros de cor
    QPixmap black(symbol.size());
    black.fill(Qt::transparent);
    {
        QPainter p(&black);
        p.drawPixmap(0, 0, symbol);
        p.setCompositionMode(QPainter::CompositionMode_SourceIn);
        p.fillRect(black.rect(), QColor(Qt::black));
    }
    const QColor base = kindInfo(kind).color;
    constexpr double tint = 0.55; // quanto do branco entra na mistura
    const QColor background(qRound(base.red() + (255 - base.red()) * tint),
                            qRound(base.green() + (255 - base.green()) * tint),
                            qRound(base.blue() + (255 - base.blue()) * tint));
    QIcon icon;
    for (int size : {16, 22, 32, 48}) {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(background);
        p.drawRoundedRect(QRectF(0, 0, size, size), size * 0.22, size * 0.22);
        const int inner = qRound(size * 0.72);
        const QPixmap glyph = black.scaled(inner, inner, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        p.drawPixmap((size - glyph.width()) / 2, (size - glyph.height()) / 2, glyph);
        p.end();
        icon.addPixmap(pixmap);
    }
    return icon;
}

} // namespace vx::ui
