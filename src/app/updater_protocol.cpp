#include "updater_protocol.h"

#include "foundation/app_paths.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QIODevice>
#include <QJsonDocument>

namespace updater {

QString serverName()
{
    const QByteArray dataDir = QDir::cleanPath(vx::foundation::userDataDir()).toLower().toUtf8();
    const QByteArray hash = QCryptographicHash::hash(dataDir, QCryptographicHash::Sha1).toHex().left(12);
    return QStringLiteral("VxCardBinder.Updater.") + QString::fromLatin1(hash);
}

QString executablePath()
{
#ifdef Q_OS_WIN
    const QString name = QStringLiteral("VxCardBinderUpdater.exe");
#else
    const QString name = QStringLiteral("VxCardBinderUpdater");
#endif
    return QDir(QCoreApplication::applicationDirPath()).filePath(name);
}

QByteArray encode(const QJsonObject &message)
{
    return QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n';
}

QList<QJsonObject> readMessages(QIODevice *device)
{
    QList<QJsonObject> messages;
    while (device->canReadLine()) {
        const QByteArray line = device->readLine().trimmed();
        if (line.isEmpty())
            continue;
        const QJsonDocument document = QJsonDocument::fromJson(line);
        if (document.isObject())
            messages.append(document.object());
    }
    return messages;
}

QJsonArray cardsToJson(const QList<vx::domain::Card> &cards)
{
    QJsonArray array;
    for (const vx::domain::Card &card : cards) {
        const int variants = card.variants != vx::domain::kVariantsUnknown
                                 ? card.variants
                                 : vx::domain::variantsFromJson(card.sourceJson.toUtf8());
        array.append(QJsonObject{
            {QStringLiteral("l"), card.language},
            {QStringLiteral("i"), card.id},
            {QStringLiteral("r"), card.rarity},
            {QStringLiteral("c"), card.category},
            {QStringLiteral("a"), card.illustrator},
            {QStringLiteral("v"), variants},
        });
    }
    return array;
}

QList<vx::domain::Card> cardsFromJson(const QJsonArray &array)
{
    QList<vx::domain::Card> cards;
    cards.reserve(array.size());
    for (const QJsonValue &value : array) {
        const QJsonObject object = value.toObject();
        vx::domain::Card card;
        card.language = object.value(QStringLiteral("l")).toString();
        card.id = object.value(QStringLiteral("i")).toString();
        card.rarity = object.value(QStringLiteral("r")).toString();
        card.category = object.value(QStringLiteral("c")).toString();
        card.illustrator = object.value(QStringLiteral("a")).toString();
        card.variants = object.value(QStringLiteral("v")).toInt(vx::domain::kVariantsUnknown);
        card.detailsLoaded = true;
        cards.append(card);
    }
    return cards;
}

QJsonArray toJson(const QStringList &values)
{
    QJsonArray array;
    for (const QString &value : values)
        array.append(value);
    return array;
}

QStringList toStringList(const QJsonArray &array)
{
    QStringList values;
    values.reserve(array.size());
    for (const QJsonValue &value : array)
        values.append(value.toString());
    return values;
}

} // namespace updater
