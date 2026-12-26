#pragma once
#include <Windows.h>

namespace fc5::desktop {
bool install_input_hook(void* target, void* replacement, void** trampoline, const char* name);
void discover_dinput(HMODULE module);
}
