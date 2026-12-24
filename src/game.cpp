#include "game.h"
#include <psapi.h>
#include <tlhelp32.h>
#include <intrin.h>
#include <algorithm>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

namespace game {
std::atomic<State> state{State::Waiting};
u64 base = 0;
Thread cur;

namespace {
constexpr u32 kTickRva = 0x03DE2550;                             // script interpreter: rcx = script thread
constexpr u8 kTickProlog[19] = {0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xEC,0xD8,0x04,0x00,0x00};
constexpr u32 kNativeLockRva = 0x0AAD44E0, kNativeUnlockRva = 0x04D9DAB0;
constexpr u32 kStoryProgram = 0x17CA1D94, kSharedProgram = 0x08D17348, kStoryModes = 0x0E8E47D1;

std::unordered_map<u64, u64> g_natives;                          // hash -> handler; written once, then only zeroed on the script thread
std::unordered_set<u64> g_complained;
thread_local bool t_inTick = false;
std::atomic_flag g_busy = ATOMIC_FLAG_INIT;
std::mutex g_postLock;
std::vector<std::function<void()>> g_posted;
std::vector<std::function<void(double)>> g_ticks;
std::vector<std::coroutine_handle<Task::promise_type>> g_tasks, g_newTasks;

struct NativeCtx { u64* args; u64* ret; int count; int pad; u64 tail[6]; };
static_assert(offsetof(NativeCtx, ret) == 8 && offsetof(NativeCtx, count) == 0x10);

DWORD guarded(u64 fn, NativeCtx* c) {
    __try { reinterpret_cast<void (*)(NativeCtx*)>(fn)(c); return 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return GetExceptionCode(); }
}
void releaseLock(u64 lock) {
    __try { reinterpret_cast<void (*)(u64)>(base + kNativeUnlockRva)(lock); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
}  // namespace

bool readable(u64 p, size_t n) {
    if (p < 0x10000 || p + n < p) return false;
    for (u64 q = p; q < p + n;) {
        MEMORY_BASIC_INFORMATION m;
        if (!VirtualQuery(reinterpret_cast<void*>(q), &m, sizeof m) || m.State != MEM_COMMIT || (m.Protect & PAGE_GUARD) || !(m.Protect & 0xEE)) return false;
        q = reinterpret_cast<u64>(m.BaseAddress) + m.RegionSize;
    }
    return true;
}
bool peek(u64 p, void* out, size_t n) {
    if (p < 0x10000) return false;
    __try { memcpy(out, reinterpret_cast<const void*>(p), n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool poke(u64 p, const void* in, size_t n) {
    if (p < 0x10000) return false;
    __try { memcpy(reinterpret_cast<void*>(p), in, n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool inTick() { return t_inTick; }

u32 joaat(const char* s) {
    u32 h = 0;
    for (; *s; ++s) { h += u8(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s); h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; h += h << 15; return h;
}
u64 modelKey(const char* s) {
    std::string t(s);
    for (char& c : t) c = c == '\\' ? '/' : (c >= 'A' && c <= 'Z') ? char(c + 32) : c;
    const u64 c1 = 0x87c37b91114253d5ull, c2 = 0x4cf5ad432745937full;
    auto mix = [](u64 k) { k ^= k >> 33; k *= 0xff51afd7ed558ccdull; k ^= k >> 33; k *= 0xc4ceb9fe1a85ec53ull; return k ^ (k >> 33); };
    u64 h1 = 0, h2 = 0; const size_t n = t.size(); size_t i = 0;
    for (; i + 16 <= n; i += 16) {
        u64 k1, k2; memcpy(&k1, &t[i], 8); memcpy(&k2, &t[i + 8], 8);
        h1 ^= _rotl64(k1 * c1, 31) * c2; h1 = (_rotl64(h1, 27) + h2) * 5 + 0x52dce729;
        h2 ^= _rotl64(k2 * c2, 33) * c1; h2 = (_rotl64(h2, 31) + h1) * 5 + 0x38495ab5;
    }
    u8 tail[16]{}; memcpy(tail, t.data() + i, n - i);
    u64 k1, k2; memcpy(&k1, tail, 8); memcpy(&k2, tail + 8, 8);
    h2 ^= _rotl64(k2 * c2, 33) * c1; h1 ^= _rotl64(k1 * c1, 31) * c2;
    h1 ^= n; h2 ^= n; h1 += h2; h2 += h1; h1 = mix(h1); h2 = mix(h2);
    return h1 + h2;
}

// Every native handler answers a "who are you" query (negative argument count) with its own hash:
//     mov rax,[ctx] / mov rcx,imm64 hash / mov [rax],rcx        48 B9 <hash> 48 89 08
// so the whole table can be read out of the code; .pdata gives each handler's first byte.
bool attach(u64 image) {
    const u32 pe = rd<u32>(image + 0x3C);
    if (rd<u32>(image + pe + 8) != kStamp || rd<u32>(image + pe + 0x50) != kImageSize) return false;
    base = image;
    const u16 sections = rd<u16>(image + pe + 6), opt = rd<u16>(image + pe + 20);
    u64 text = 0, textSize = 0;
    for (u16 i = 0; i < sections; ++i) {
        const u64 s = image + pe + 24 + opt + 40ull * i;
        char name[9]{}; peek(s, name, 8);
        if (!strcmp(name, ".text")) { textSize = rd<u32>(s + 8); text = image + rd<u32>(s + 12); }
    }
    const u64 dir = image + pe + 24 + 112 + 3 * 8;               // exception directory
    const auto* fn = reinterpret_cast<const RUNTIME_FUNCTION*>(image + rd<u32>(dir));
    const size_t count = rd<u32>(dir + 4) / sizeof(RUNTIME_FUNCTION);
    if (!text || !readable(text, textSize) || !readable(reinterpret_cast<u64>(fn), count * sizeof *fn)) return false;
    g_natives.reserve(9000);
    const u8 *p = reinterpret_cast<const u8*>(text), *end = p + textSize - 16;
    while (p < end && (p = static_cast<const u8*>(memchr(p, 0x48, end - p)))) {
        if (p[1] != 0xB9 || p[10] != 0x48 || p[11] != 0x89 || p[12] != 0x08) { ++p; continue; }
        u64 hash; memcpy(&hash, p + 2, 8);
        const DWORD rva = DWORD(reinterpret_cast<u64>(p) - image);
        const auto* it = std::upper_bound(fn, fn + count, rva, [](DWORD r, const RUNTIME_FUNCTION& f) { return r < f.BeginAddress; });
        if (it != fn && rva < (it - 1)->EndAddress) {
            const u8* f = reinterpret_cast<const u8*>(image + (it - 1)->BeginAddress);
            for (int k = 0; k < 40; ++k)                         // cmp dword ptr [rcx+10h],0
                if (f[k] == 0x83 && f[k + 1] == 0x79 && f[k + 2] == 0x10 && !f[k + 3]) { g_natives.emplace(hash, reinterpret_cast<u64>(f)); break; }
        }
        p += 13;
    }
    logf("natives: %zu handlers indexed", g_natives.size());
    return g_natives.size() > 1000;
}
u64 handler(u64 hash) { auto it = g_natives.find(hash); return it == g_natives.end() ? 0 : it->second; }
size_t nativeCount() { return g_natives.size(); }

bool invoke(u64 hash, Args& a, u64* ret) {
    if (!t_inTick) { logf("native %016llX called off the script thread", hash); return false; }
    const u64 fn = handler(hash);
    if (!fn) { if (g_complained.insert(hash).second) logf("native %016llX is not available", hash); return false; }
    NativeCtx c{a.v, ret, a.n, 0, {}};
    const u64 lock = base + kNativeLockRva;                      // recursive mutex every native takes: owner in the high dword, depth at +0x10
    const int depth = rd<int>(lock + 0x10); const u32 me = rd<u32>(cur.tls + 0x1454);
    const bool held = u32(rd<u64>(lock) >> 32) == me;
    if (const DWORD code = guarded(fn, &c)) {
        for (int i = 0; i < 8 && u32(rd<u64>(lock) >> 32) == me && rd<int>(lock + 0x10) > (held ? depth : 0); ++i) releaseLock(lock);
        logf("native %016llX faulted (%08lX): switched off until restart", hash, code);
        g_natives[hash] = 0;
        return false;
    }
    return true;
}

void start(Task t) { g_newTasks.push_back(t.h); }
void post(std::function<void()> f) { std::lock_guard l(g_postLock); g_posted.push_back(std::move(f)); }
void onTick(std::function<void(double)> f) { g_ticks.push_back(std::move(f)); }

namespace {
u64 g_original = 0;
double g_lastStory = 0, g_last = 0;

bool imports(u64 program, u32 name) {
    const u32 n = rd<u32>(program + 0x144); const u64 t = rd<u64>(program + 0x148);
    if (!t || n > 512) return false;
    for (u32 i = 0; i < n; ++i) if (rd<u32>(t + 24ull * i + 8) == name) return true;
    return false;
}
bool isStoryRoot(u64 root) {
    static std::unordered_map<u64, bool> known;
    if (auto it = known.find(root); it != known.end()) return it->second;
    if (known.size() > 512) known.clear();
    return known[root] = imports(root, kStoryProgram) && imports(root, kSharedProgram) && imports(root, kStoryModes);
}
u64 tlsBlockFor(u64 thread) {                                    // runners remap the title's TLS index, so match the block by content
    static int slot = -1;
    const u64 slots = __readgsqword(0x58);
    auto at = [&](int k) { const u64 b = rd<u64>(slots + 8ull * k); return b && rd<u64>(b + 0x1478) == thread ? b : 0; };
    if (slot >= 0) if (const u64 b = at(slot)) return b;
    for (int k = 0; k < 128; ++k) if (const u64 b = at(k)) { if (k != slot) logf("script TLS slot: %d", k); slot = k; return b; }
    return 0;
}
void runTick(double t) {
    const double dt = g_last > 0 ? std::min(t - g_last, 0.1) : 0.016;
    g_last = t;
    std::vector<std::function<void()>> work;
    { std::lock_guard l(g_postLock); work.swap(g_posted); }
    for (auto& f : work) f();
    for (auto& f : g_ticks) f(dt);
    g_tasks.insert(g_tasks.end(), g_newTasks.begin(), g_newTasks.end()); g_newTasks.clear();
    for (size_t i = 0; i < g_tasks.size();) {
        auto h = g_tasks[i];
        if (h.promise().wake <= t) h.resume();
        if (h.done()) { h.destroy(); g_tasks.erase(g_tasks.begin() + i); } else ++i;
    }
}
u64 __fastcall detour(u64 thread, u64 a, u64 b, u64 c) {
    if (!t_inTick && !g_busy.test_and_set(std::memory_order_acquire)) {
        const double t = nowSec();
        if (t - g_last >= 0.004 && rd<u8>(thread + 0x10) == 1) {
            const u64 root = rd<u64>(thread + 0x20);
            const bool story = root && isStoryRoot(root);
            if (story) g_lastStory = t;
            if (story || t - g_lastStory > 0.5)                  // no story thread (menus, some missions): borrow any live one
                if (const u64 tls = tlsBlockFor(thread)) {
                    cur = {thread, tls, root, story};
                    state.store(State::Running, std::memory_order_relaxed);
                    t_inTick = true; runTick(t); t_inTick = false;
                }
        }
        g_busy.clear(std::memory_order_release);
    }
    return reinterpret_cast<u64 (__fastcall*)(u64, u64, u64, u64)>(g_original)(thread, a, b, c);
}
bool patch(u64 at, const void* bytes, size_t n) {
    DWORD old;
    if (!VirtualProtect(reinterpret_cast<void*>(at), n, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(reinterpret_cast<void*>(at), bytes, n);
    VirtualProtect(reinterpret_cast<void*>(at), n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(at), n);
    return true;
}
void jumpTo(u8* out, u64 target) { const u8 j[6] = {0xFF, 0x25, 0, 0, 0, 0}; memcpy(out, j, 6); memcpy(out + 6, &target, 8); }
u8* allocNear(u64 at) {
    for (u64 d = 0x10000; d < 0x70000000; d += 0x10000)
        for (u64 p : {at + d, at - d})
            if (void* m = VirtualAlloc(reinterpret_cast<void*>(p & ~0xFFFFull), 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)) return static_cast<u8*>(m);
    return nullptr;
}
// Patches with every other thread stopped, and only when none of them is inside the bytes being replaced.
bool patchFrozen(u64 at, const void* bytes, size_t n) {
    std::vector<HANDLE> threads; threads.reserve(1024);
    for (int attempt = 0; attempt < 50; ++attempt) {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snap == INVALID_HANDLE_VALUE) return false;
        THREADENTRY32 e{sizeof e};
        for (BOOL ok = Thread32First(snap, &e); ok; ok = Thread32Next(snap, &e))
            if (e.th32OwnerProcessID == GetCurrentProcessId() && e.th32ThreadID != GetCurrentThreadId() && threads.size() < 1024)
                if (HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, e.th32ThreadID)) threads.push_back(h);
        CloseHandle(snap);
        bool clear = true, ok = false;                           // nothing below may allocate until the threads run again
        for (HANDLE h : threads) SuspendThread(h);
        for (HANDLE h : threads) {
            CONTEXT c; c.ContextFlags = CONTEXT_CONTROL;
            if (GetThreadContext(h, &c) && c.Rip > at && c.Rip < at + n) clear = false;
        }
        if (clear) ok = patch(at, bytes, n);
        for (HANDLE h : threads) ResumeThread(h);
        for (HANDLE h : threads) CloseHandle(h);
        threads.clear();
        if (clear) return ok;
        Sleep(5);
    }
    return false;
}
}  // namespace

bool installHook() {
    const u64 at = base + kTickRva; u8 now[19]{};
    if (!peek(at, now, 19)) return false;
    if (!memcmp(now, kTickProlog, 19)) {
        u8* tramp = static_cast<u8*>(VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (!tramp) return false;
        memcpy(tramp, now, 19); jumpTo(tramp + 19, at + 19);
        g_original = reinterpret_cast<u64>(tramp);
        u8 code[19]; memset(code, 0x90, 19); jumpTo(code, reinterpret_cast<u64>(&detour));
        return patchFrozen(at, code, 19);
    }
    if (now[0] == 0xE9) {                                        // another script hook came first: run in front of it
        int rel; memcpy(&rel, now + 1, 4);
        u8* stub = allocNear(at);
        if (!stub) return false;
        g_original = at + 5 + rel; jumpTo(stub, reinterpret_cast<u64>(&detour));
        rel = int(reinterpret_cast<u64>(stub) - (at + 5));
        logf("script tick already hooked: chaining");
        return patchFrozen(at + 1, &rel, 4);
    }
    if (now[0] == 0xFF && now[1] == 0x25) {
        int rel; memcpy(&rel, now + 2, 4);
        const u64 slot = at + 6 + rel, mine = reinterpret_cast<u64>(&detour);
        g_original = rd<u64>(slot);
        logf("script tick already hooked: chaining");
        return g_original && patchFrozen(slot, &mine, 8);
    }
    logf("script tick has unexpected bytes %02X %02X %02X", now[0], now[1], now[2]);
    return false;
}

// ---- unlocks: both copies of the game's "does unlock X have flag Y" test
namespace {
constexpr u32 kFlagTest[2] = {0x0093E920, 0x006132B0};           // rcx = unlock list, edx = id, r8b = flag
constexpr u8 kFlagProlog[13] = {0x53, 0x48, 0x83, 0xEC, 0x20, 0x83, 0x79, 0x04, 0x00, 0x44, 0x89, 0xC3, 0x00};
constexpr u32 kRulesFrom = 0x02EB0000, kRulesTo = 0x02F30000;    // the progression rules, where "X is unlocked" can grant Y
using FlagTest = u8 (__fastcall*)(u64, u32, u8);
FlagTest g_flagTest[2]{}; std::atomic<u8> g_assumed{0};
std::atomic<u32> g_asked[1024]{}; bool g_told[1024]{};           // fixed size: this runs on many of the game's threads
void remember(u32 id) {
    for (u32 i = 0, k = id * 0x9E3779B1u >> 22; i < 32; ++i, k = (k + 1) & 1023) {
        u32 was = g_asked[k].load(std::memory_order_relaxed);
        if (was == id || (!was && g_asked[k].compare_exchange_strong(was, id)) || was == id) return;
    }
}
template <int I> u8 __fastcall flagTest(u64 list, u32 id, u8 flag) {
    const u8 real = g_flagTest[I](list, id, flag);
    if (real || !id || !(flag & g_assumed.load(std::memory_order_relaxed))) return real;
    const u64 from = reinterpret_cast<u64>(_ReturnAddress()) - base;
    if (from >= kRulesFrom && from < kRulesTo) return real;
    remember(id); return 1;
}
bool hookFlagTests() {
    static int done = 0; if (done) return done > 0;
    done = -1; const u64 mine[2] = {reinterpret_cast<u64>(&flagTest<0>), reinterpret_cast<u64>(&flagTest<1>)}; u8* stub[2]{};
    for (int i = 0; i < 2; ++i) {                                // check and prepare both before touching either
        const u64 at = base + kFlagTest[i]; u8 now[12]{};
        if (!peek(at, now, 12) || memcmp(now, kFlagProlog, 12)) { logf("unlocks: unexpected code at %X", kFlagTest[i]); return false; }
        if (!(stub[i] = allocNear(at))) { logf("unlocks: no room near the game"); return false; }
        jumpTo(stub[i], mine[i]); memcpy(stub[i] + 16, now, 5); jumpTo(stub[i] + 21, at + 5);
        g_flagTest[i] = reinterpret_cast<FlagTest>(stub[i] + 16);
    }
    for (int i = 0; i < 2; ++i) {
        const u64 at = base + kFlagTest[i]; u8 code[5] = {0xE9}; const int rel = int(reinterpret_cast<u64>(stub[i]) - (at + 5)); memcpy(code + 1, &rel, 4);
        if (!patchFrozen(at, code, 5)) { logf("unlocks: hook %d failed", i); return false; }   // a first hook alone still answers truthfully
    }
    done = 1; logf("unlocks: hooked"); return true;
}
}  // namespace
bool assumeUnlocks(u8 bits) {
    if (bits && !hookFlagTests()) return false;
    g_assumed = bits; return true;
}
std::vector<u32> newlyAssumed() {
    std::vector<u32> o; for (int i = 0; i < 1024; ++i) if (!g_told[i]) if (const u32 id = g_asked[i]) { g_told[i] = true; o.push_back(id); }
    return o;
}

// ---- the game's own save requests
namespace {
constexpr u64 kSaveNative[2] = {0xC558FB942845F764, 0x25B9A814D864F969};   // the free-roam autosave; a story save, with 0 or 1
constexpr u8 kNativeProlog[6] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28};
constexpr u32 kAutosaveJob = 0x078B2680;
using Native = void (*)(NativeCtx*); Native g_saveNative[2]{}; std::atomic<bool> g_holding{false}, g_held{false};
template <int I> void saveNative(NativeCtx* c) {
    if (g_holding && (I == 0 || (c->count >= 1 && u32(c->args[0]) <= 1))) { g_held = true; if (c->ret) c->ret[0] = 1; return; }
    g_saveNative[I](c);
}
bool hookSaves() {
    static int done = 0; if (done) return done > 0;
    done = -1; const u64 mine[2] = {reinterpret_cast<u64>(&saveNative<0>), reinterpret_cast<u64>(&saveNative<1>)}; u8* stub[2]{}; u64 at[2]{};
    for (int i = 0; i < 2; ++i) {                                // check and prepare both before touching either
        u8 now[6]{}; at[i] = handler(kSaveNative[i]);
        if (!at[i] || !peek(at[i], now, 6) || memcmp(now, kNativeProlog, 6)) { logf("saves: unexpected code in %016llX", kSaveNative[i]); return false; }
        if (!(stub[i] = allocNear(at[i]))) { logf("saves: no room near the game"); return false; }
        jumpTo(stub[i], mine[i]); memcpy(stub[i] + 16, now, 6); jumpTo(stub[i] + 22, at[i] + 6); g_saveNative[i] = reinterpret_cast<Native>(stub[i] + 16);
    }
    for (int i = 0; i < 2; ++i) {
        u8 code[6] = {0xE9, 0, 0, 0, 0, 0x90}; const int rel = int(reinterpret_cast<u64>(stub[i]) - (at[i] + 5)); memcpy(code + 1, &rel, 4);
        if (!patchFrozen(at[i], code, 6)) { logf("saves: hook %d failed", i); return false; }
    }
    done = 1; logf("saves: hooked"); return true;
}
}  // namespace
bool holdAutosaves(bool on) {
    if (!on) { g_holding = false; return true; }
    if (!hookSaves()) return false;
    if (!g_holding) { g_held = false; g_holding = true; } return true;
}
bool heldAutosave() { return g_held.exchange(false); }
bool autosaving() {
    if (const u64 job = rd<u64>(base + kAutosaveJob); job && rd<int>(job + 8) == 1) return true;
    for (int op = 0; op < 2; ++op) if (call<int>(0x086AC7EAE4F9A5D4, op) == 1) return true;
    return false;
}

void boot() {
    logf("waiting for the game image");
    for (;;) {                                                   // the runner maps the title after loading mods
        HMODULE mods[1024]; DWORD need = 0;
        u64 found = 0;
        if (EnumProcessModules(GetCurrentProcess(), mods, sizeof mods, &need))
            for (DWORD i = 0; i < std::min<DWORD>(need / sizeof(HMODULE), 1024) && !found; ++i) {
                const u64 m = reinterpret_cast<u64>(mods[i]); const u32 pe = rd<u32>(m + 0x3C);
                if (rd<u32>(m + pe + 8) == kStamp && rd<u32>(m + pe + 0x50) == kImageSize) found = m;
            }
        if (!found) {                                            // or maps it by hand, outside the module list
            MEMORY_BASIC_INFORMATION r; u64 at = 0x10000;
            while (VirtualQuery(reinterpret_cast<void*>(at), &r, sizeof r)) {
                const u64 b = reinterpret_cast<u64>(r.BaseAddress);
                if (r.State == MEM_COMMIT && b == reinterpret_cast<u64>(r.AllocationBase) && (r.Protect & 0xEE) && !(r.Protect & PAGE_GUARD) && rd<u16>(b) == 0x5A4D) {
                    const u32 pe = rd<u32>(b + 0x3C);
                    if (pe < 0x1000 && rd<u32>(b + pe + 8) == kStamp && rd<u32>(b + pe + 0x50) == kImageSize) { found = b; break; }
                }
                if (b + r.RegionSize <= at) break;
                at = b + r.RegionSize;
            }
        }
        if (found && readable(found + kTickRva, 19)) {
            logf("game image at %llX", found);
            bool known = false, ok = false;                      // the runner may still be filling the image in: give it a minute
            for (int i = 0; i < 60 && !ok; ++i) {
                if (i) Sleep(1000);
                g_natives.clear(); known = attach(found); ok = known && installHook();
            }
            if (!known) { state = State::Unsupported; logf("this build is not supported"); return; }
            state = ok ? State::Ready : State::HookFailed;
            logf(ok ? "script hook installed" : "script hook failed");
            return;
        }
        Sleep(500);
    }
}
}  // namespace game
