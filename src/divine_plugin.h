/* DiVIne plugin interface. A plugin is a normal x64 .asi (DLL) in DiVIne\plugins.
 *   HMODULE d = GetModuleHandleA("DiVIne.asi");
 *   auto onTick = (DiVIne_OnTick_t)GetProcAddress(d, "DiVIne_OnTick");
 * Call DiVIne_Invoke only from inside a tick callback: natives must run on the game's script thread. */
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef void (*DiVIne_TickFn)(double seconds_since_last, void* user);
typedef int (*DiVIne_ApiVersion_t)(void);                         /* 1 */
typedef void (*DiVIne_OnTick_t)(DiVIne_TickFn fn, void* user);
/* args: 8-byte slots (entities and vectors take two). result: at least 4 slots. Returns 1 on success. */
typedef int (*DiVIne_Invoke_t)(uint64_t hash, const uint64_t* args, int count, uint64_t* result);
typedef uint32_t (*DiVIne_Joaat_t)(const char* text);
typedef uint64_t (*DiVIne_ModelKey_t)(const char* name);
typedef void (*DiVIne_Toast_t)(const wchar_t* text);
typedef void (*DiVIne_Log_t)(const char* text);
#ifdef __cplusplus
}
#endif
