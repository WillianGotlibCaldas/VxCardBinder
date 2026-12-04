#pragma once

#include <QString>

namespace vx::foundation {

// Pastas do usuário. Dados importantes em %APPDATA%, cache em %LOCALAPPDATA%.
// As funções criam a pasta se ela não existir.
QString userDataDir();      // %APPDATA%\VxCardBinder
QString cacheDir();         // %LOCALAPPDATA%\VxCardBinder
QString imageCacheDir();    // %LOCALAPPDATA%\VxCardBinder\images (antigo, só para migrar)
QString crashLogDir();      // %LOCALAPPDATA%\VxCardBinder\crashes (registros de travamento)

// Cada biblioteca (um cardgame: "pokemon", "magic"...) tem base e imagens próprias.
QString libraryDataDir(const QString &libraryId);   // %APPDATA%\VxCardBinder\<id>
QString libraryCacheDir(const QString &libraryId);  // %LOCALAPPDATA%\VxCardBinder\<id>
QString databaseFilePath(const QString &libraryId); // %APPDATA%\VxCardBinder\<id>\collection.db
QString imageLibraryDir(const QString &libraryId);  // %LOCALAPPDATA%\VxCardBinder\<id>\library\images (regra R4)

// Instalações de antes das bibliotecas por jogo guardavam tudo na raiz:
// collection.db, library\ e downloads\ (só Pokémon). Move esses itens para a
// pasta da biblioteca indicada, sem sobrescrever o que já existir lá.
// Devolve false e preenche error se algum item não pôde ser movido.
bool migrateLegacyLayout(const QString &libraryId, QString *error = nullptr);

} // namespace vx::foundation
