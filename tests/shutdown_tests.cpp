#include "../fc5vr/src/FarCry5/FarCry5Shutdown.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace fc5::shutdown;

int main() {
    for (UINT msg : {WM_CLOSE, WM_SYSCOMMAND, WM_DESTROY, WM_NCDESTROY,
                     WM_QUIT, WM_QUERYENDSESSION, WM_ENDSESSION})
        assert(passthrough(msg, 0));
    assert(passthrough(WM_SYSCOMMAND, SC_CLOSE | 3));
    assert(passthrough(WM_SYSKEYDOWN, VK_F4));
    assert(!passthrough(WM_SYSKEYDOWN, VK_F5) && !passthrough(WM_KEYDOWN, VK_F4));
    Watch w;
    HWND a = reinterpret_cast<HWND>(1), b = reinterpret_cast<HWND>(2);
    w.track(a);
    for (UINT msg : {WM_SHOWWINDOW, WM_ACTIVATEAPP, WM_SYSCOMMAND, WM_QUIT, WM_QUERYENDSESSION})
        assert(!w.observe(a, msg, 0));
    assert(!w.observe(b, WM_DESTROY, 0));
    assert(w.observe(a, WM_CLOSE, 100));
    auto ticket = w.generation;
    assert(w.evaluate(ticket, 2599, false, false) == Action::Wait);
    assert(w.evaluate(ticket, 2600, true, false) == Action::Cancel);
    auto fallback = w;
    fallback.check_close(2200, true);
    assert(!fallback.destroyed);
    fallback.check_close(2400, false);
    assert(fallback.evaluate(ticket, 4899, false, false) == Action::Wait);
    assert(fallback.evaluate(ticket, 4900, false, false) == Action::Exit);
    assert(!w.observe(a, WM_DESTROY, 1300));
    assert(!w.observe(a, WM_NCDESTROY, 1350) && w.since == 1300);
    assert(w.evaluate(ticket, 3799, false, false) == Action::Wait);
    assert(w.evaluate(ticket, 3800, false, false) == Action::Exit);
    assert(w.evaluate(ticket, 3800, false, true) == Action::Cancel);
    w.track(b);
    assert(w.evaluate(ticket, 4000, false, false) == Action::Cancel);
    assert(w.observe(b, WM_NCDESTROY, 4001));
    assert(w.evaluate(ticket, 7000, false, false) == Action::Cancel);
    ticket = w.generation;
    w.cancel();
    assert(w.evaluate(ticket, 7000, false, false) == Action::Cancel);
    std::puts("Lifecycle pass-through and headless watchdog passed");
}
