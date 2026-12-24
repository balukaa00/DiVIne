// Smallest possible DiVIne plugin.
#include <windows.h>
#include "../src/divine_plugin.h"
static DWORD WINAPI go(LPVOID) {
    HMODULE d = GetModuleHandleA("DiVIne.asi");
    if (auto log = reinterpret_cast<DiVIne_Log_t>(GetProcAddress(d, "DiVIne_Log"))) log("hello from sample");
    return 0;
}
BOOL WINAPI DllMain(HMODULE, DWORD why, LPVOID) { if (why == DLL_PROCESS_ATTACH) CloseHandle(CreateThread(nullptr, 0, go, nullptr, 0, nullptr)); return TRUE; }
