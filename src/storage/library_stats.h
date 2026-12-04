#pragma once

#include <QString>

namespace vx::storage {

// Números de uma biblioteca para a tela inicial, lidos sem abri-la de fato.
struct LibraryStats
{
    bool exists = false;   // a base já foi criada (a biblioteca já foi aberta)
    int decks = 0;         // decks do usuário
    int ownedCopies = 0;   // cópias na coleção (soma das quantidades)
    int ownedCards = 0;    // cartas diferentes na coleção (sem contar acabamento)
};

// Lê os números da base em filePath, somente leitura, por uma conexão própria
// que é fechada antes de voltar. Não aplica migrações nem cria o arquivo:
// base inexistente ou tabela que ainda não existe contam como zero.
LibraryStats readLibraryStats(const QString &filePath);

} // namespace vx::storage
