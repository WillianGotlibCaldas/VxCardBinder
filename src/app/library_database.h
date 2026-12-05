#pragma once

#include "storage/library_files.h"

#include <QString>

namespace vx::storage {
class Database;
}

// Arquivos SQLite da biblioteca `libraryId` (catálogo, usuário, arquivo
// antigo e semente do instalador).
vx::storage::LibraryFiles libraryFiles(const QString &libraryId);

// Separa o arquivo antigo e instala/renova o catálogo pela semente
// (storage::prepareLibraryFiles). Só o processo principal chama, antes de
// abrir a biblioteca.
bool prepareLibrary(const QString &libraryId, QString *error = nullptr);

// Abre catalog.db + user.db da biblioteca numa conexão.
bool openLibraryDatabase(vx::storage::Database &database, const QString &libraryId, QString *error = nullptr);

// Arquivo com a coleção e os decks: user.db ou, antes da separação, o antigo.
QString userDataFile(const QString &libraryId);
