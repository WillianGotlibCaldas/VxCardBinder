#pragma once

#include <QString>

namespace vx::foundation {

// Registro de travamento. Quando o programa cai por uma exceção não tratada
// (acesso inválido, por exemplo), grava em `dir`:
//   crash-AAAAMMDD-hhmmss.txt : exceção e pilha da thread, com função,
//                               arquivo e linha (quando há PDB ao lado do .exe)
//   crash-AAAAMMDD-hhmmss.dmp : minidump, para abrir no Visual Studio/WinDbg
// Depois deixa o Windows seguir como antes (relatório de erro e fechamento).
// Chamar uma vez, no começo do main. Fora do Windows não faz nada.
void installCrashLog(const QString &dir);

} // namespace vx::foundation
