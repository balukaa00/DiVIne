// DiVIne engine: finds the game image, resolves natives by hash, runs work on the game's script thread.
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <atomic>
#include <coroutine>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <type_traits>
#include <vector>

using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t; using i64 = int64_t;

struct alignas(16) Ent { u64 a = 0, b = 0; explicit operator bool() const { return a != 0; } bool operator==(const Ent& o) const { return a == o.a && b == o.b; } };
struct alignas(16) V3 { float x = 0, y = 0, z = 0, w = 0; };
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }

void logf(const char* fmt, ...);
double nowSec();
std::wstring widen(const std::string& s);
std::string narrow(const std::wstring& s);

namespace game {
constexpr u32 kStamp = 0x6AF783D4, kImageSize = 0x0B06D000;      // GTA VI 1.0.2.1

enum class State { Waiting, Unsupported, HookFailed, Ready, Running };
extern std::atomic<State> state;
extern u64 base;                                                 // image base once found

bool readable(u64 p, size_t n);
bool peek(u64 p, void* out, size_t n);                           // SEH-guarded copy
bool poke(u64 p, const void* in, size_t n);
template <class T> T rd(u64 p) { T v{}; peek(p, &v, sizeof v); return v; }

bool attach(u64 imageBase);                                      // validate the build and index every native handler
u64 handler(u64 hash);                                           // absolute address, 0 when missing or disabled
size_t nativeCount();
bool installHook();
// The game keeps one list of unlocks, one flag byte each. While bits are set here, shops, menus and scripts are told those flags are on.
// The list itself is never written, and the game's progression rules always get the true answer, so nothing is granted for good.
constexpr u8 kUnlocked = 2, kUnlockVisible = 4;
bool assumeUnlocks(u8 bits);                                     // false when the game's code isn't what this build should have
std::vector<u32> newlyAssumed();                                 // ids that would have been refused, each reported once
// Holding the saves the game makes by itself: while on, its two save requests are answered "done" and remembered, and nothing is written.
bool holdAutosaves(bool on);                                     // script thread; false when the game's code isn't what this build should have
bool heldAutosave();                                             // was one asked for since the last time this was called?
bool autosaving();                                               // script thread: the game is writing one right now, or is about to
void boot();                                                     // worker thread: wait for the game, attach, hook

u32 joaat(const char* s);
u64 modelKey(const char* s);                                     // low 64 bits of MurmurHash3_x64_128, lower-cased

// ---- the script thread currently being serviced (valid inside the tick only)
struct Thread { u64 thread = 0, tls = 0, root = 0; bool story = false; };
extern Thread cur;
bool inTick();

// ---- native calls
struct alignas(32) Args { u64 v[32]{}; int n = 0; };
template <class T> void push(Args& a, const T& x) {
    if constexpr (std::is_same_v<T, bool>) a.v[a.n++] = x ? 1 : 0;
    else if constexpr (std::is_pointer_v<T>) a.v[a.n++] = reinterpret_cast<u64>(x);
    else if constexpr (std::is_same_v<T, std::nullptr_t>) a.v[a.n++] = 0;
    else if constexpr (sizeof(T) == 16) { memcpy(&a.v[a.n], &x, 16); a.n += 2; }
    else if constexpr (std::is_integral_v<T> || std::is_enum_v<T>) {
        if constexpr (sizeof(T) <= 4) a.v[a.n++] = static_cast<u32>(x); else a.v[a.n++] = static_cast<u64>(x);
    } else { static_assert(std::is_same_v<T, float>, "pass floats as float"); memcpy(&a.v[a.n++], &x, 4); }
}
bool invoke(u64 hash, Args& a, u64* ret);
template <class R = void, class... A> R call(u64 hash, A... args) {
    Args a; (push(a, args), ...);
    alignas(32) u64 ret[8]{};
    const bool ok = invoke(hash, a, ret);
    if constexpr (std::is_void_v<R>) { (void)ok; return; }
    else if constexpr (std::is_same_v<R, bool>) return ok && static_cast<u8>(ret[0]) != 0;
    else { R r{}; if (ok) memcpy(&r, ret, sizeof(R)); return r; }
}

// ---- script-thread scheduling: coroutines instead of WAIT()
struct Task {
    struct promise_type {
        double wake = 0;
        Task get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
        std::suspend_always initial_suspend() noexcept { return {}; }
        std::suspend_always final_suspend() noexcept { return {}; }
        void return_void() {}
        void unhandled_exception() { logf("task: unhandled C++ exception"); }
    };
    std::coroutine_handle<promise_type> h;
};
struct wait {                                                    // co_await game::wait{}: next frame; wait{s}: seconds
    double s = 0;
    bool await_ready() const noexcept { return false; }
    void await_suspend(std::coroutine_handle<Task::promise_type> h) const { h.promise().wake = s > 0 ? nowSec() + s : 0; }
    void await_resume() const noexcept {}
};
void start(Task t);                                              // script thread only
void post(std::function<void()> f);                              // any thread
void onTick(std::function<void(double dt)> f);                   // register before boot
}  // namespace game
