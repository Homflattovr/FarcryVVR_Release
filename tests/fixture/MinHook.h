#pragma once
// Only the C ABI used in the fixture. The implementation is the checkout's
// prebuilt x64 MinHook library. Production includes the upstream header.
enum MH_STATUS { MH_OK=0, MH_ERROR_ALREADY_INITIALIZED=1 };
extern "C" {
MH_STATUS WINAPI MH_Initialize();
MH_STATUS WINAPI MH_CreateHook(void*,void*,void**);
MH_STATUS WINAPI MH_EnableHook(void*);
const char* WINAPI MH_StatusToString(MH_STATUS);
}
