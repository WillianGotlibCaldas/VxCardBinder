#pragma once

#include <QString>

namespace vx::foundation {

// Pastas do usuário. Dados importantes em %APPDATA%, cache em %LOCALAPPDATA%.
// As funções criam a pasta se ela não existir.
QString userDataDir();      // %APPDATA%\VxCardBinder
QString cacheDir();         // %LOCALAPPDATA%\VxCardBinder
QString databaseFilePath(); // %APPDATA%\VxCardBinder\collection.db
QString imageCacheDir();    // %LOCALAPPDATA%\VxCardBinder\images (antigo, só para migrar)
QString imageLibraryDir();  // %LOCALAPPDATA%\VxCardBinder\library\images (regra R4)
QString crashLogDir();      // %LOCALAPPDATA%\VxCardBinder\crashes (registros de travamento)

} // namespace vx::foundation
