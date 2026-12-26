// Exercise the real Win32 worker in a dedicated, windowless test child.
// Only the test process can be terminated. No game, logger or hooks needed.
#include <windows.h>
#include <cassert>
#include <cstdio>
namespace spdlog {
struct logger {
    void warn(const char* line) { std::puts(line); }
    void flush() { std::fflush(stdout); }
};
}
#include "../fc5vr/extern/vrframework/src/WindowShutdown.hpp"

int main(int argc, char**) {
    _set_error_mode(_OUT_TO_STDERR);
    if (argc == 2) {
        using namespace fc5::shutdown;
        HWND wnd = CreateWindowW(L"STATIC", L"", WS_OVERLAPPED, 0,0,10,10,
                                  nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
        assert(wnd && !IsWindowVisible(wnd));
        track(wnd);
        assert(monitor(wnd));
        auto log = std::make_shared<spdlog::logger>();
        observe(wnd, WM_CLOSE, log);
        assert(!monitor(wnd));
        track(nullptr); // stale worker must not exit this child
        Sleep(2700);
        track(wnd);
        assert(monitor(wnd));
        observe(wnd, WM_DESTROY, log);
        assert(DestroyWindow(wnd));
        assert(!monitor(wnd));
        Sleep(5000);
        return 2; // timeout failed
    }
    wchar_t file[MAX_PATH]{};
    assert(GetModuleFileNameW(nullptr, file, MAX_PATH));
    wchar_t command[] = L"shutdown_worker_tests.exe child";
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION process{};
    auto start = GetTickCount64();
    assert(CreateProcessW(file,command,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&process));
    assert(WaitForSingleObject(process.hProcess, 10000) == WAIT_OBJECT_0);
    DWORD code{};
    assert(GetExitCodeProcess(process.hProcess,&code) && code == 0);
    const auto elapsed = GetTickCount64()-start;
    assert(elapsed >= 5150);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    std::printf("Win32 worker cancelled and rearmed, isolated child exited after %llu ms\n",elapsed);
}
