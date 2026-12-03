#include "foundation/libraries.h"

namespace vx::foundation {

const QList<LibraryInfo> &libraries()
{
    static const QList<LibraryInfo> list = {
        {QStringLiteral("pokemon"), QStringLiteral("Pokémon")},
        {QStringLiteral("magic"), QStringLiteral("Magic: The Gathering")},
    };
    return list;
}

const LibraryInfo &libraryOrDefault(const QString &id)
{
    for (const LibraryInfo &info : libraries()) {
        if (info.id == id)
            return info;
    }
    return libraries().first();
}

QString legacyLibraryId()
{
    return QStringLiteral("pokemon");
}

} // namespace vx::foundation
