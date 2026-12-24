// Where the pictures are, what they are called and the store's format come from Kerosene (MIT): see licenses\NOTICE.md.
#include "pictures.h"
#include "game.h"
#include "ttpf.h"
#include <windows.h>
#include <algorithm>
#include <condition_variable>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <thread>

namespace {
struct Kept { pics::Shown shown; uint64_t used = 0; };
constexpr size_t kKept = 24; constexpr double kAgain = 30; constexpr int64_t kOwnStore = 100ll << 20;   // 512 KB a picture; the store is looked for again after this long; a mod pack's patch of it is far smaller
std::mutex g_lock; std::condition_variable g_cv; std::wstring g_want; std::map<std::wstring, Kept> g_kept; uint64_t g_clock = 0; double g_missing = -1e9; bool g_started = false;
std::vector<std::pair<uint64_t, std::wstring>> g_models;

// the pictures that aren't called GRID_SML_L_VEH_<MODEL>
const std::pair<const char*, const char*> kNames[] = {
    {"cometretro", "comet_retro"}, {"italirsx", "itali_rsx"}, {"wymankitcar", "wyman_kitcar"}, {"216cstreamer", "216c_streamer"}, {"comet7", "comet7_excon_motel_salton_preset1"}, {"gauntlet5", "gauntlet5_excon_shippingcontainer_preset1"},
    {"tulip2", "tulip2_cmp_s4s_importgarage_preset01"}, {"baller8", "baller8_unique_washingtonbeach_black_preset1"}, {"coastguard", "coastguard_police"}, {"polmav", "polmav_unique_policespecial_preset1"}, {"digger", "digger_bucket"}, {"taco", "taco_truck"}, {"inflatableflamingo", "flamingo"}};
uint64_t keyOf(const std::wstring& model) { if (!model.compare(0, 4, L"key:")) return wcstoull(model.c_str() + 4, nullptr, 16); std::string m = narrow(model); for (auto& [a, b] : kNames) if (m == a) { m = b; break; } return ttpf::name64("grid_sml_l_veh_" + m); }

int64_t sizeOf(const std::wstring& p) { WIN32_FILE_ATTRIBUTE_DATA d; return !GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d) || (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? -1 : int64_t(uint64_t(d.nFileSizeHigh) << 32 | d.nFileSizeLow); }
struct Search {
    std::wstring best; int64_t size = kOwnStore; std::vector<std::wstring> seen;
    void from(std::wstring dir) {                                // this folder and the four above it
        if (!dir.compare(0, 4, L"\\\\?\\") && dir.compare(0, 8, L"\\\\?\\UNC\\")) dir.erase(0, 4);
        for (int up = 0; up < 5 && !dir.empty(); ++up) {
            while (!dir.empty() && (dir.back() == L'\\' || dir.back() == L'/')) dir.pop_back();
            if (std::find(seen.begin(), seen.end(), dir) != seen.end()) return;
            seen.push_back(dir); const std::wstring p = dir + L"\\data\\ttdb\\ui\\ttdb_ui.ttpf"; if (const int64_t n = sizeOf(p); n > size) { size = n; best = p; }
            const size_t cut = dir.find_last_of(L"\\/"); if (cut == std::wstring::npos) return; dir.resize(cut);
        }
    }
};
void fromOpenFiles(Search& s) {                                  // the game reads its own files through this process, whatever started it
    struct Handle { HANDLE value; ULONG_PTR count, pointers; ULONG access, type, attributes, reserved; }; struct Snapshot { ULONG_PTR count, reserved; Handle list[1]; };
    using Query = LONG(NTAPI*)(HANDLE, ULONG, PVOID, ULONG, PULONG); const auto q = reinterpret_cast<Query>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess")); if (!q) return;
    std::vector<ULONG_PTR> buf(1 << 17); bool ok = false;        // 51: ProcessHandleInformation
    for (int k = 0; k < 4 && !ok; ++k) { ULONG need = 0; const ULONG have = ULONG(buf.size() * sizeof(ULONG_PTR)); const LONG r = q(GetCurrentProcess(), 51, buf.data(), have, &need); ok = r >= 0; if (!ok) { if (r != LONG(0xC0000004)) return; buf.resize(std::max<size_t>(buf.size() * 2, need / sizeof(ULONG_PTR) + 8192)); } }
    if (!ok) return; const auto* n = reinterpret_cast<const Snapshot*>(buf.data()); std::vector<wchar_t> path(4096);
    for (ULONG_PTR k = 0; k < n->count && s.best.empty(); ++k) {
        const HANDLE h = n->list[k].value; if (GetFileType(h) != FILE_TYPE_DISK) continue;
        const DWORD len = GetFinalPathNameByHandleW(h, path.data(), DWORD(path.size()) - 1, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS); if (len && len < path.size() - 1) { std::wstring p(path.data(), len); if (const size_t d = p.rfind(L"\\data\\"); d != std::wstring::npos) p.resize(d); s.from(p); }
    }
}
std::wstring findStore(const char** how) {
    if (!pics::testStore.empty()) { *how = "test"; return pics::testStore; }
    Search s; std::vector<wchar_t> b(4096); *how = "the program's folder";
    if (GetModuleFileNameW(nullptr, b.data(), 4095)) s.from(b.data()); if (GetCurrentDirectoryW(4095, b.data())) s.from(b.data()); if (!s.best.empty()) return s.best;
    *how = "Vodka's settings";
    if (GetEnvironmentVariableW(L"APPDATA", b.data(), 4095)) {
        std::ifstream f(std::wstring(b.data()) + L"\\app.skuza.vodka\\launcher-config.json", std::ios::binary); const std::string t((std::istreambuf_iterator<char>(f)), {}); size_t k = t.find("\"gameDir\"");
        if (k != std::string::npos && (k = t.find(':', k)) != std::string::npos && (k = t.find('"', k)) != std::string::npos) { std::string d; for (++k; k < t.size() && t[k] != '"'; ++k) { if (t[k] == '\\' && k + 1 < t.size()) ++k; d += t[k]; } s.from(widen(d)); }
    }
    if (!s.best.empty()) return s.best;
    *how = "a file the game has open"; fromOpenFiles(s); return s.best;
}
bool openStore() {
    if (ttpf::isOpen()) return true;
    const double t = nowSec(); { std::lock_guard l(g_lock); if (t - g_missing < kAgain) return false; }
    const char* how = ""; const std::wstring p = findStore(&how); std::string why = "not found"; const bool ok = !p.empty() && ttpf::open(p, &why);
    if (ok) logf("pictures: %s, through %s, %.0f ms", narrow(p).c_str(), how, (nowSec() - t) * 1000); else logf("pictures: %s %s", narrow(p).c_str(), why.c_str());
    if (!ok) { std::lock_guard l(g_lock); g_missing = nowSec(); } return ok;
}
pics::Shown load(const std::wstring& model) {
    if (!openStore()) return {pics::State::NoStore, nullptr};
    const uint64_t key = keyOf(model); if (!ttpf::has(key)) return {pics::State::None, nullptr};
    ttpf::Picture p; std::string why; if (!ttpf::decode(key, &p, 1, &why)) { logf("pictures: %s: %s", narrow(model).c_str(), why.c_str()); return {pics::State::None, nullptr}; }
    auto out = std::make_shared<pics::Picture>(); out->w = p.width; out->h = p.height; out->bgra = std::move(p.bgra); return {pics::State::Ready, out};
}
void worker() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    for (;;) {
        std::wstring model; { std::unique_lock l(g_lock); g_cv.wait(l, [] { return !g_want.empty(); }); model = std::move(g_want); g_want.clear(); }
        pics::Shown s{pics::State::None, nullptr}; try { s = load(model); } catch (const std::exception& e) { logf("pictures: %s", e.what()); }
        { std::lock_guard l(g_lock); auto& k = g_kept[model]; k.shown = std::move(s); k.used = ++g_clock; while (g_kept.size() > kKept) g_kept.erase(std::min_element(g_kept.begin(), g_kept.end(), [](auto& a, auto& b) { return a.second.used < b.second.used; })); }
        if (pics::wake) pics::wake();
    }
}
}  // namespace

namespace pics {
void (*wake)() = nullptr; std::wstring testStore;
void init(std::vector<std::pair<uint64_t, std::wstring>> models) { g_models = std::move(models); }
std::wstring nameOf(uint64_t key) { for (auto& [k, n] : g_models) if (k == key) return n; return L""; }
Shown get(const std::wstring& model) {
    std::lock_guard l(g_lock); const auto it = g_kept.find(model);
    if (it != g_kept.end()) { if (it->second.shown.state != State::NoStore || nowSec() - g_missing < kAgain) { it->second.used = ++g_clock; return it->second.shown; } g_kept.erase(it); }
    g_want = model; if (!g_started) { g_started = true; std::thread(worker).detach(); } g_cv.notify_one(); return {};   // only the row you're on: the ones you scrolled past don't matter any more
}
}  // namespace pics
