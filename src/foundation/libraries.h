#pragma once

#include <QList>
#include <QString>

namespace vx::foundation {

// Uma biblioteca por cardgame. Cada uma tem base, imagens e fontes próprias;
// o id dá nome à pasta (ver app_paths.h) e é gravado nas configurações.
struct LibraryInfo
{
    QString id;   // "pokemon", "magic"
    QString name; // nome exibido no menu Arquivo e no título da janela
};

// Bibliotecas conhecidas, na ordem do menu.
const QList<LibraryInfo> &libraries();

// Biblioteca com esse id; sem correspondência, a primeira da lista.
const LibraryInfo &libraryOrDefault(const QString &id);

// Id da biblioteca que existia antes da divisão por jogo (só Pokémon).
QString legacyLibraryId();

} // namespace vx::foundation
