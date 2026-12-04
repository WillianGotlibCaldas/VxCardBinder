#include "ui/game_emblem.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QStringList>
#include <QSvgRenderer>
#include <QtMath>

namespace vx::ui {

QString gameAssetFile(const QString &gameId, const QString &baseName)
{
    const QStringList folders = {
        QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("games/%1").arg(gameId)),
        QStringLiteral(":/vx/games/%1").arg(gameId),
    };
    for (const QString &folder : folders) {
        for (const char *extension : {"svg", "png", "jpg"}) {
            const QString path = QStringLiteral("%1/%2.%3").arg(folder, baseName, QLatin1String(extension));
            if (QFileInfo::exists(path))
                return path;
        }
    }
    return {};
}

bool hasLogoFile(const QString &gameId)
{
    return !gameAssetFile(gameId, QStringLiteral("logo")).isEmpty();
}

namespace {

// Desenha o arquivo centrado no quadrado, sem distorcer
bool paintLogoFile(QPainter &painter, const QString &path, const QRectF &box)
{
    if (path.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive)) {
        QSvgRenderer renderer(path);
        if (!renderer.isValid())
            return false;
        QSizeF size = renderer.defaultSize();
        if (size.isEmpty())
            size = box.size();
        size.scale(box.size(), Qt::KeepAspectRatio);
        renderer.render(&painter, QRectF(box.center() - QPointF(size.width() / 2, size.height() / 2), size));
        return true;
    }
    QImageReader reader(path);
    const QImage image = reader.read();
    if (image.isNull())
        return false;
    QSizeF size = image.size();
    size.scale(box.size(), Qt::KeepAspectRatio);
    const QRectF target(box.center() - QPointF(size.width() / 2, size.height() / 2), size);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(target, image);
    return true;
}

// Pokémon: esfera dividida, metade de cima na cor do jogo, faixa e botão
void paintPokemon(QPainter &painter, const QRectF &box, const QColor &accent)
{
    const qreal pen = box.width() * 0.05;
    const QRectF ball = box.adjusted(pen, pen, -pen, -pen);
    const QColor outline(0x22, 0x22, 0x22);

    QPainterPath top;
    top.moveTo(ball.center());
    top.arcTo(ball, 0, 180);
    top.closeSubpath();
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
    painter.drawEllipse(ball);
    painter.setBrush(accent);
    painter.drawPath(top);

    painter.setPen(QPen(outline, pen));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(ball);
    painter.drawLine(QPointF(ball.left(), ball.center().y()), QPointF(ball.right(), ball.center().y()));

    const qreal button = ball.width() * 0.30;
    painter.setBrush(Qt::white);
    painter.drawEllipse(ball.center(), button / 2, button / 2);
    painter.setPen(QPen(outline, pen * 0.6));
    painter.drawEllipse(ball.center(), button / 4, button / 4);
}

// Magic: disco escuro com as cinco cores de mana em pentágono
void paintMagic(QPainter &painter, const QRectF &box, const QColor &accent)
{
    const qreal pen = box.width() * 0.05;
    const QRectF disc = box.adjusted(pen, pen, -pen, -pen);
    painter.setPen(QPen(accent, pen));
    painter.setBrush(QColor(0x1E, 0x1A, 0x17));
    painter.drawEllipse(disc);

    // Branco, azul, preto, vermelho e verde, a partir do topo, sentido horário
    static const QColor mana[] = {QColor(0xF8, 0xE7, 0xB9), QColor(0x0E, 0x68, 0xAB), QColor(0x5A, 0x4E, 0x4A),
                                  QColor(0xD3, 0x20, 0x2A), QColor(0x00, 0x73, 0x3E)};
    const qreal orbit = disc.width() * 0.28;
    const qreal radius = disc.width() * 0.14;
    painter.setPen(QPen(QColor(0xF0, 0xE6, 0xD2), pen * 0.4));
    for (int i = 0; i < 5; ++i) {
        const qreal angle = qDegreesToRadians(-90.0 + i * 72.0);
        const QPointF center = disc.center() + QPointF(qCos(angle) * orbit, qSin(angle) * orbit);
        painter.setBrush(mana[i]);
        painter.drawEllipse(center, radius, radius);
    }
}

// Qualquer outro jogo: círculo na cor dele com as iniciais
void paintInitials(QPainter &painter, const QRectF &box, const QColor &accent, const QString &name)
{
    const qreal pen = box.width() * 0.04;
    const QRectF disc = box.adjusted(pen, pen, -pen, -pen);
    painter.setPen(QPen(accent.darker(130), pen));
    painter.setBrush(accent);
    painter.drawEllipse(disc);

    QFont font = painter.font();
    font.setBold(true);
    font.setPixelSize(qMax(1, int(disc.height() * 0.38)));
    painter.setFont(font);
    painter.setPen(Qt::white);
    painter.drawText(disc, Qt::AlignCenter, gameInitials(name));
}

} // namespace

QString gameInitials(const QString &name)
{
    QString initials;
    static const QRegularExpression separators(QStringLiteral("[^\\w]+"),
                                               QRegularExpression::UseUnicodePropertiesOption);
    const QStringList words = name.split(separators, Qt::SkipEmptyParts);
    for (const QString &word : words) {
        initials += word.at(0).toUpper();
        if (initials.size() == 2)
            break;
    }
    return initials.isEmpty() ? QStringLiteral("?") : initials;
}

QPixmap gameLogo(const QString &gameId, const QString &name, const QColor &accent, const QSize &size,
                 qreal devicePixelRatio)
{
    const qreal ratio = qMax(1.0, devicePixelRatio);
    QPixmap pixmap(size * ratio);
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box(QPointF(0, 0), QSizeF(size));

    const QString file = gameAssetFile(gameId, QStringLiteral("logo"));
    if (!file.isEmpty() && paintLogoFile(painter, file, box))
        return pixmap;

    // Emblema desenhado: quadrado no centro da área
    const qreal side = qMin(box.width(), box.height());
    const QRectF square(box.center() - QPointF(side / 2, side / 2), QSizeF(side, side));
    if (gameId == QLatin1String("pokemon"))
        paintPokemon(painter, square, accent);
    else if (gameId == QLatin1String("magic"))
        paintMagic(painter, square, accent);
    else
        paintInitials(painter, square, accent, name);
    return pixmap;
}

} // namespace vx::ui
