#pragma once

#include <QString>

namespace vx::storage {

// Arquivos SQLite de uma biblioteca (um jogo).
struct LibraryFiles
{
    QString catalog;     // catálogo (%LOCALAPPDATA%\VxCardBinder\<jogo>\catalog.db)
    QString user;        // coleção e decks (%APPDATA%\VxCardBinder\<jogo>\user.db)
    QString legacy;      // arquivo único até a versão 1.1.0 (collection.db)
    QString seedCatalog; // semente do instalador (<instalação>\seed\<jogo>\catalog.db)
};

// Deixa `catalog` e `user` prontos para Database::open. Roda no processo
// principal, antes de qualquer conexão com a biblioteca:
//   1. collection.db antigo: a coleção e os decks vão para user.db; o
//      catálogo vem da semente (ou, sem semente, é convertido do arquivo
//      antigo). O arquivo antigo só é apagado depois que os dois existem.
//   2. Semente mais nova que a que originou o catálogo (ou catálogo ausente):
//      o catálogo é trocado pela semente. Nada do usuário está nele.
// Falha ao trocar por uma semente mais nova não é erro: o catálogo atual
// continua valendo.
bool prepareLibraryFiles(const LibraryFiles &files, QString *error = nullptr);

// Cria `catalogPath` com o catálogo de um collection.db antigo (migrado até a
// versão 16): JSON de origem enxuto e comprimido, acabamentos calculados.
// Também usado pela ferramenta que gera a semente.
bool convertLegacyCatalog(const QString &legacyPath, const QString &catalogPath, QString *error = nullptr);

// Data (ISO 8601) da semente que originou o catálogo; vazio se não veio de uma.
QString seedBuiltAt(const QString &catalogPath);

} // namespace vx::storage
