// Entry point, plugin loader and the exported plugin interface.
#include "game.h"
#include "menu.h"
#include "paths.h"
#include "pad.h"
#include "ui.h"
#include "divine_plugin.h"
#include <algorithm>
#include <filesystem>
#include <mutex>
#include <thread>

HMODULE g_module = nullptr;
namespace {
std::mutex g_pluginLock; std::vector<std::wstring> g_plugins;
HMODULE loadGuarded(const wchar_t* path, DWORD* why) { __try { HMODULE m = LoadLibraryW(path); *why = m ? 0 : GetLastError(); return m; } __except (EXCEPTION_EXECUTE_HANDLER) { *why = GetExceptionCode(); return nullptr; } }
struct PluginTick { DiVIne_TickFn fn; void* user; bool dead; }; std::vector<PluginTick> g_pluginTicks;   // script thread only
bool tickGuarded(PluginTick& p, double dt) { __try { p.fn(dt, p.user); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
void runPluginTicks(double dt) { for (size_t i = 0; i < g_pluginTicks.size(); ++i) if (!g_pluginTicks[i].dead && !tickGuarded(g_pluginTicks[i], dt)) { g_pluginTicks[i].dead = true; logf("a plugin crashed in its tick and was stopped"); toast(L"A plugin crashed and was stopped"); } }
}
std::string resourceText(int id) {
    HRSRC r = FindResourceW(g_module, MAKEINTRESOURCEW(id), RT_RCDATA); if (!r) return {};
    HGLOBAL h = LoadResource(g_module, r); const char* p = static_cast<const char*>(LockResource(h)); return p ? std::string(p, SizeofResource(g_module, r)) : std::string{};
}
std::vector<std::wstring> loadedPlugins() { std::lock_guard l(g_pluginLock); return g_plugins; }
void rescanPlugins() {
    const std::wstring dir = g_data + L"\\plugins"; std::vector<std::filesystem::path> found; std::error_code ec;
    for (auto& f : std::filesystem::directory_iterator(dir, ec)) if (f.is_regular_file(ec) && !_wcsicmp(f.path().extension().c_str(), L".asi")) found.push_back(f.path());
    std::sort(found.begin(), found.end()); int added = 0;
    for (auto& p : found) {
        const std::wstring name = p.filename().wstring(); { std::lock_guard l(g_pluginLock); if (std::find(g_plugins.begin(), g_plugins.end(), name) != g_plugins.end()) continue; }
        DWORD why = 0;
        if (loadGuarded(p.c_str(), &why)) { std::lock_guard l(g_pluginLock); g_plugins.push_back(name); ++added; logf("plugin loaded: %s", narrow(name).c_str()); }
        else { logf("plugin failed: %s (error %lu)", narrow(name).c_str(), why); toast(L"Couldn't load " + name); }
    }
    if (added) toast(std::to_wstring(added) + (added == 1 ? L" plugin loaded" : L" plugins loaded"));
}
extern "C" {
__declspec(dllexport) int DiVIne_ApiVersion() { return 1; }
__declspec(dllexport) void DiVIne_OnTick(DiVIne_TickFn fn, void* user) { if (fn) game::post([=] { g_pluginTicks.push_back({fn, user, false}); }); }
__declspec(dllexport) int DiVIne_Invoke(uint64_t hash, const uint64_t* args, int count, uint64_t* result) {
    if (count < 0 || count > 32 || (count && !args)) return 0;
    game::Args a; if (count) memcpy(a.v, args, count * 8ull); a.n = count; alignas(32) u64 ret[8]{};
    if (!game::invoke(hash, a, ret)) return 0;
    if (result) memcpy(result, ret, 32); return 1;
}
__declspec(dllexport) uint32_t DiVIne_Joaat(const char* s) { return s ? game::joaat(s) : 0; }
__declspec(dllexport) uint64_t DiVIne_ModelKey(const char* s) { return s ? game::modelKey(s) : 0; }
__declspec(dllexport) void DiVIne_Toast(const wchar_t* s) { if (s) toast(s); }
__declspec(dllexport) void DiVIne_Log(const char* s) { if (s) logf("plugin: %s", s); }
}
#ifndef DIVINE_TEST
static void run() {
    wchar_t path[MAX_PATH]; GetModuleFileNameW(g_module, path, MAX_PATH);
    g_dir = std::filesystem::path(path).parent_path().wstring(); g_data = g_dir + L"\\DiVIne";
    std::error_code ec; std::filesystem::create_directories(g_data + L"\\plugins", ec);
    if (HANDLE once = CreateMutexW(nullptr, FALSE, (L"DiVIne." + std::to_wstring(GetCurrentProcessId())).c_str()); !once || GetLastError() == ERROR_ALREADY_EXISTS) return;  // loaded twice
    logf("DiVIne 2.3"); loadOptions(); initFeatures(); game::onTick(runPluginTicks); rescanPlugins();
    std::thread(uiThread).detach(); std::thread(keyThread).detach(); std::thread(pad::thread).detach(); game::boot();
}
BOOL WINAPI DllMain(HMODULE m, DWORD why, LPVOID) {
    if (why == DLL_PROCESS_ATTACH) { g_module = m; DisableThreadLibraryCalls(m); if (HANDLE t = CreateThread(nullptr, 0, [](LPVOID) -> DWORD { run(); return 0; }, nullptr, 0, nullptr)) CloseHandle(t); }
    return TRUE;
}
#endif
