#include "crashlog.h"

#if defined(_WIN32)
#include <windows.h>
#include <cstdio>
#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <exception>
#include <mutex>

namespace {
struct CrashBuffer {
    wchar_t directory[MAX_PATH]{};
    char tail[64][768]{};
    LONG count{};
    LONG head{};
    char latest[768]{};
};
CrashBuffer g;
std::terminate_handler gPreviousTerminate{};

void CopyText(char* destination, size_t capacity, std::string_view text) {
    if (!capacity) return;
    auto n=std::min(capacity-1,text.size());
    std::memcpy(destination,text.data(),n);
    destination[n]=0;
}

void WriteCrashFile(EXCEPTION_POINTERS* exception, char const* reason) {
    wchar_t path[MAX_PATH];
    _snwprintf_s(path,_countof(path),_TRUNCATE,L"%s\\robokill-crash.log",
        g.directory[0]?g.directory:L".");
    FILE* file=nullptr;
    // The handler must avoid the CRT text encoding layer.  In particular,
    // `ccs=UTF-8` can leave a partially converted stream when an SEH handler
    // runs during a failed frame.  All checkpoint text is ASCII/UTF-8 bytes,
    // so append to a binary stream and flush it explicitly.
    _wfopen_s(&file,path,L"ab");
    if (!file) return;
    SYSTEMTIME now{};
    GetLocalTime(&now);
    std::fprintf(file,"\n[%04u-%02u-%02u %02u:%02u:%02u.%03u] %s\n",
        now.wYear,now.wMonth,now.wDay,now.wHour,now.wMinute,now.wSecond,now.wMilliseconds,
        reason?reason:"unhandled exception");
    if (exception && exception->ExceptionRecord) {
        auto const* record=exception->ExceptionRecord;
        std::fprintf(file,"exception=0x%08lX address=%p flags=0x%08lX\n",
            record->ExceptionCode,record->ExceptionAddress,record->ExceptionFlags);
    }
    std::fprintf(file,"pid=%lu tid=%lu latest=%s\n",GetCurrentProcessId(),GetCurrentThreadId(),g.latest);
    LONG count=std::min<LONG>(g.count,64);
    LONG start=(g.head-count+64)%64;
    for (LONG i=0;i<count;++i) std::fprintf(file,"tail[%ld]=%s\n",i,g.tail[(start+i)%64]);
    std::fflush(file);
    std::fclose(file);
}

LONG WINAPI UnhandledException(EXCEPTION_POINTERS* exception) {
    WriteCrashFile(exception,"SEH");
    return EXCEPTION_EXECUTE_HANDLER;
}

void TerminateHandler() {
    WriteCrashFile(nullptr,"std::terminate");
    if (gPreviousTerminate) gPreviousTerminate();
    std::abort();
}
}

void RoboInstallCrashHandler() {
    SetUnhandledExceptionFilter(UnhandledException);
    gPreviousTerminate=std::set_terminate(TerminateHandler);
}

void RoboSetCrashDirectory(std::filesystem::path const& directory) {
    auto text=directory.wstring();
    wcsncpy_s(g.directory,_countof(g.directory),text.c_str(),_TRUNCATE);
}

void RoboCrashCheckpoint(std::string_view line) {
    auto slot=InterlockedIncrement(&g.head)-1;
    slot%=64;
    CopyText(g.tail[slot],_countof(g.tail[slot]),line);
    CopyText(g.latest,_countof(g.latest),line);
    auto count=InterlockedIncrement(&g.count);
    if (count>64) InterlockedExchange(&g.count,64);
}

void RoboWriteCrashReport(std::string const& reason) {
    WriteCrashFile(nullptr, reason.c_str());
}

void RoboCrashShutdownMarker() {
    RoboCrashCheckpoint("shutdown clean");
}

#else
void RoboInstallCrashHandler() {}
void RoboSetCrashDirectory(std::filesystem::path const&) {}
void RoboCrashCheckpoint(std::string_view) {}
void RoboWriteCrashReport(std::string const&) {}
void RoboCrashShutdownMarker() {}
#endif
