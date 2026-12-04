#include "foundation/libraries.h"

namespace vx::foundation {

const QList<LibraryInfo> &libraries()
{
    static const QList<LibraryInfo> list = {
        // Novo cardgame: uma linha aqui (e o módulo em createGameServices).
        // A tela inicial ganha o card dele sozinha.
        {QStringLiteral("pokemon"), QStringLiteral("Pokémon"), 0xE3350D},
        {QStringLiteral("magic"), QStringLiteral("Magic: The Gathering"), 0x8C5A2B},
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
