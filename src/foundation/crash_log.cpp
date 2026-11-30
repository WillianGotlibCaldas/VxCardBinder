#include "foundation/crash_log.h"

#include <QDir>

#ifdef Q_OS_WIN

#include <windows.h>

#include <dbghelp.h>

#include <cstdio>
#include <cstring>
#include <cwchar>

namespace {

// Preenchido em installCrashLog: dentro do filtro não se aloca memória nem se
// usa Qt, porque o processo pode estar corrompido
wchar_t g_dir[MAX_PATH] = {};
volatile LONG g_writing = 0;

const char *moduleName(HANDLE process, DWORD64 address, char *buffer, DWORD size)
{
    const auto base = static_cast<DWORD64>(SymGetModuleBase64(process, address));
    if (!base || !GetModuleFileNameA(reinterpret_cast<HMODULE>(base), buffer, size))
        return "?";
    const char *slash = std::strrchr(buffer, '\\');
    return slash ? slash + 1 : buffer;
}

void writeStack(FILE *out, EXCEPTION_POINTERS *exception)
{
    HANDLE process = GetCurrentProcess();
    SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
    SymInitialize(process, nullptr, TRUE);

    const EXCEPTION_RECORD *record = exception->ExceptionRecord;
    std::fprintf(out, "Exceção 0x%08lX em %p\n", record->ExceptionCode, record->ExceptionAddress);
    if (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2)
        std::fprintf(out, "Acesso inválido (%s) no endereço 0x%llX\n",
                     record->ExceptionInformation[0] == 0 ? "leitura"
                     : record->ExceptionInformation[0] == 1 ? "escrita" : "execução",
                     static_cast<unsigned long long>(record->ExceptionInformation[1]));
    std::fprintf(out, "\nPilha:\n");

    CONTEXT context = *exception->ContextRecord;
    STACKFRAME64 frame = {};
#if defined(_M_X64)
    const DWORD machine = IMAGE_FILE_MACHINE_AMD64;
    frame.AddrPC.Offset = context.Rip;
    frame.AddrFrame.Offset = context.Rbp;
    frame.AddrStack.Offset = context.Rsp;
#elif defined(_M_ARM64)
    const DWORD machine = IMAGE_FILE_MACHINE_ARM64;
    frame.AddrPC.Offset = context.Pc;
    frame.AddrFrame.Offset = context.Fp;
    frame.AddrStack.Offset = context.Sp;
#endif
    frame.AddrPC.Mode = AddrModeFlat;
    frame.AddrFrame.Mode = AddrModeFlat;
    frame.AddrStack.Mode = AddrModeFlat;

    for (int depth = 0; depth < 64; ++depth) {
        if (!StackWalk64(machine, process, GetCurrentThread(), &frame, &context, nullptr, SymFunctionTableAccess64,
                         SymGetModuleBase64, nullptr)
            || frame.AddrPC.Offset == 0)
            break;
        const DWORD64 address = frame.AddrPC.Offset;

        char module[MAX_PATH] = {};
        alignas(SYMBOL_INFO) char symbolBuffer[sizeof(SYMBOL_INFO) + 512] = {};
        auto *symbol = reinterpret_cast<SYMBOL_INFO *>(symbolBuffer);
        symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
        symbol->MaxNameLen = 511;
        DWORD64 symbolOffset = 0;
        const bool hasSymbol = SymFromAddr(process, address, &symbolOffset, symbol);

        IMAGEHLP_LINE64 line = {};
        line.SizeOfStruct = sizeof(line);
        DWORD lineOffset = 0;
        const bool hasLine = SymGetLineFromAddr64(process, address, &lineOffset, &line);

        std::fprintf(out, "#%02d %s!%s+0x%llX", depth, moduleName(process, address, module, MAX_PATH),
                     hasSymbol ? symbol->Name : "?", static_cast<unsigned long long>(symbolOffset));
        if (hasLine)
            std::fprintf(out, "  %s:%lu", line.FileName, line.LineNumber);
        std::fprintf(out, "\n");
    }
    SymCleanup(process);
}

LONG WINAPI writeCrashLog(EXCEPTION_POINTERS *exception)
{
    // Uma vez só, mesmo que o próprio registro falhe
    if (InterlockedExchange(&g_writing, 1) != 0)
        return EXCEPTION_CONTINUE_SEARCH;

    SYSTEMTIME now;
    GetLocalTime(&now);
    wchar_t base[MAX_PATH + 64];
    std::swprintf(base, MAX_PATH + 64, L"%ls\\crash-%04u%02u%02u-%02u%02u%02u", g_dir, now.wYear, now.wMonth,
                  now.wDay, now.wHour, now.wMinute, now.wSecond);

    wchar_t path[MAX_PATH + 72];
    std::swprintf(path, MAX_PATH + 72, L"%ls.dmp", base);
    HANDLE dump = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (dump != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION info = {GetCurrentThreadId(), exception, FALSE};
        const auto type = static_cast<MINIDUMP_TYPE>(MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithThreadInfo);
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), dump, type, &info, nullptr, nullptr);
        CloseHandle(dump);
    }

    std::swprintf(path, MAX_PATH + 72, L"%ls.txt", base);
    FILE *out = nullptr;
    if (_wfopen_s(&out, path, L"w") == 0 && out) {
        std::fprintf(out, "VxCardBinder travou em %04u-%02u-%02u %02u:%02u:%02u\n", now.wYear, now.wMonth, now.wDay,
                     now.wHour, now.wMinute, now.wSecond);
        writeStack(out, exception);
        std::fclose(out);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

} // namespace

namespace vx::foundation {

void installCrashLog(const QString &dir)
{
    QDir().mkpath(dir);
    const QString native = QDir::toNativeSeparators(QDir::cleanPath(dir));
    const qsizetype length = qMin<qsizetype>(native.size(), MAX_PATH - 1);
    native.left(length).toWCharArray(g_dir);
    g_dir[length] = L'\0';
    SetUnhandledExceptionFilter(writeCrashLog);
}

} // namespace vx::foundation

#else

namespace vx::foundation {

void installCrashLog(const QString &)
{
}

} // namespace vx::foundation

#endif
