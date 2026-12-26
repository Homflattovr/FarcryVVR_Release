#pragma once
#include "FarCry5Shutdown.h"
#include <memory>
#include <mutex>
#include <spdlog/spdlog.h>

namespace fc5::shutdown {
// One main swap-chain window. Detached workers never dereference Framework
// or join from a DLL destructor. Hold the module until the worker returns.
inline std::mutex guard;
inline Watch watch;

inline void track(HWND wnd) {
    std::lock_guard lock{guard};
    watch.track(wnd);
}
inline bool monitor(HWND wnd) {
    std::lock_guard lock{guard};
    return wnd && wnd == watch.main && !watch.armed && IsWindow(wnd);
}
inline BOOL CALLBACK check_window(HWND wnd, LPARAM) {
    DWORD pid{};
    GetWindowThreadProcessId(wnd, &pid);
    return pid != GetCurrentProcessId() || !IsWindowVisible(wnd);
}
inline bool headless(HWND wnd) {
    // EnumWindows returns zero on either early stop or enumeration failure.
    return !IsWindow(wnd) && EnumWindows(check_window, 0) && !IsWindow(wnd);
}

struct Worker {
    HMODULE module;
    HWND wnd;
    uint64_t ticket;
    std::shared_ptr<spdlog::logger> logger;
};
inline DWORD WINAPI log_timeout(void* arg) {
    std::unique_ptr<Worker> job{static_cast<Worker*>(arg)};
    auto module = job->module;
    try {
        job->logger->warn("[FCVVR-ENHANCED Shutdown] Main window destroyed, forcing clean exit after 2.5s timeout");
        job->logger->flush();
    } catch (...) {}
    job.reset();
    FreeLibraryAndExitThread(module, 0);
}

inline HANDLE start(LPTHREAD_START_ROUTINE fn, HWND wnd, uint64_t ticket,
                    const std::shared_ptr<spdlog::logger>& logger) {
    HMODULE module{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
            reinterpret_cast<LPCWSTR>(fn), &module)) return nullptr;
    auto* job = new(std::nothrow) Worker{module, wnd, ticket, logger};
    if (job) {
        if (HANDLE thread = CreateThread(nullptr, 0, fn, job, 0, nullptr)) return thread;
        delete job;
    }
    FreeLibrary(module);
    return nullptr;
}

inline void run(Worker& job) {
    for (;;) {
        DWORD remaining{};
        {
            std::lock_guard lock{guard};
            if (watch.generation != job.ticket || !watch.armed) return;
            const auto now = GetTickCount64();
            if (!watch.destroyed) watch.check_close(now, IsWindow(job.wnd));
            const auto elapsed = now - watch.since;
            if (elapsed < grace_ms) remaining = static_cast<DWORD>(grace_ms - elapsed);
            if (!watch.destroyed && remaining > 50) remaining = 50;
        }
        if (remaining) {
            Sleep(remaining);
            continue;
        }
        // Never hold the watch lock around window enumeration or logging.
        const bool absent = headless(job.wnd);
        std::lock_guard lock{guard};
        if (watch.generation != job.ticket) return;
        const bool valid = IsWindow(job.wnd);
        watch.check_close(GetTickCount64(), valid);
        const auto action = watch.evaluate(job.ticket, GetTickCount64(), valid, !absent);
        if (action == Action::Cancel) { watch.cancel(); return; }
        if (action == Action::Exit) break;
    }
    if (job.logger) {
        // Bound the logger wait too. A driver teardown can hold a sink lock.
        if (HANDLE log = start(log_timeout, job.wnd, job.ticket, job.logger)) {
            WaitForSingleObject(log, 100);
            CloseHandle(log);
        }
    }
    const bool still_absent = headless(job.wnd);
    std::lock_guard lock{guard};
    if (watch.generation != job.ticket) return;
    if (watch.evaluate(job.ticket, GetTickCount64(), IsWindow(job.wnd), !still_absent) == Action::Exit)
        TerminateProcess(GetCurrentProcess(), 0);
    watch.cancel();
}
inline DWORD WINAPI worker(void* arg) {
    std::unique_ptr<Worker> job{static_cast<Worker*>(arg)};
    auto module = job->module;
    run(*job);
    job.reset();
    FreeLibraryAndExitThread(module, 0);
}
inline void observe(HWND wnd, UINT msg, const std::shared_ptr<spdlog::logger>& logger) {
    std::lock_guard lock{guard};
    if (!watch.observe(wnd, msg, GetTickCount64())) return;
    if (HANDLE thread = start(worker, wnd, watch.generation, logger))
        CloseHandle(thread);
    else
        watch.cancel();
}
}
