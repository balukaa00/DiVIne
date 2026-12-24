// Pads are read twice over. DualShock 4 and DualSense come straight from HID and everything else from XInput, both
// shared and read-only, so the runner's own reading, rumble and triggers carry on. The game gets its pads through
// GameInput whatever the runner reads them with, so one filter there hides the menu's buttons for all of them.
// Method and report layouts follow Kerosene's pads.cpp (MIT).
#include "game.h"
#include "pad.h"
#include <cfgmgr32.h>
extern "C" {
#include <hidsdi.h>
}
#include <xinput.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <mutex>
#include <vector>

namespace pad {
namespace {
std::mutex g_lock; State g_now; std::atomic<bool> g_filtering{false};

float axis(u8 v) { return std::clamp((float(v) - 127.5f) / 127.5f, -1.f, 1.f); }

struct Device {
    std::wstring path; HANDLE file = INVALID_HANDLE_VALUE, done = nullptr; OVERLAPPED io{}; u8 buf[512]{}; DWORD size = 0; bool pending = false, dualSense = false, bluetooth = false, adapter = false; State state;
    ~Device() {
        if (pending) { DWORD n; CancelIoEx(file, &io); GetOverlappedResult(file, &io, &n, TRUE); }   // the buffer is Windows' until then
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file); if (done) CloseHandle(done);
    }
    bool begin() { if (pending) return true; ResetEvent(done); io = {}; io.hEvent = done; return pending = ReadFile(file, buf, size, nullptr, &io) || GetLastError() == ERROR_IO_PENDING; }
    bool collect() {                                             // false: unplugged
        DWORD n = 0; if (!GetOverlappedResult(file, &io, &n, FALSE)) { if (GetLastError() == ERROR_IO_INCOMPLETE) return true; pending = false; return false; }
        pending = false; State s; if (parseSony(dualSense, bluetooth, buf, n, &s)) { if (adapter && n > 31 && (buf[31] & 4)) s = {}; state = s; }   // the wireless adapter talks even with no pad paired
        return true;
    }
};
std::vector<std::unique_ptr<Device>> g_devices;

void scan() {
    GUID hid; HidD_GetHidGuid(&hid); ULONG len = 0;
    if (CM_Get_Device_Interface_List_SizeW(&len, &hid, nullptr, CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS || len < 2) return;
    std::vector<wchar_t> list(len + 256); if (CM_Get_Device_Interface_ListW(&hid, nullptr, list.data(), ULONG(list.size()), CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS) return;
    for (const wchar_t* p = list.data(); *p; p += wcslen(p) + 1) {
        std::wstring low = p; for (auto& c : low) c = towlower(c);
        if (low.find(L"054c") == std::wstring::npos) continue;   // Sony's vendor id, over USB or Bluetooth
        if (std::any_of(g_devices.begin(), g_devices.end(), [&](auto& d) { return d->path == low; })) continue;
        const HANDLE probe = CreateFileW(p, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr); if (probe == INVALID_HANDLE_VALUE) continue;
        HIDD_ATTRIBUTES at{sizeof at}; HIDP_CAPS caps{}; PHIDP_PREPARSED_DATA pp = nullptr;
        if (HidD_GetAttributes(probe, &at) && HidD_GetPreparsedData(probe, &pp)) { HidP_GetCaps(pp, &caps); HidD_FreePreparsedData(pp); }
        CloseHandle(probe);
        const bool ds = at.ProductID == 0x0CE6 || at.ProductID == 0x0DF2, ds4 = at.ProductID == 0x05C4 || at.ProductID == 0x09CC || at.ProductID == 0x0BA0;
        if (at.VendorID != 0x054C || (!ds && !ds4) || caps.UsagePage != 1 || (caps.Usage != 4 && caps.Usage != 5)) continue;
        auto d = std::make_unique<Device>(); d->path = low; d->dualSense = ds; d->adapter = at.ProductID == 0x0BA0; d->bluetooth = caps.InputReportByteLength != 64; d->size = std::clamp<DWORD>(caps.InputReportByteLength, 64, sizeof d->buf);
        d->file = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (d->file == INVALID_HANDLE_VALUE) { static bool said = false; if (!said) logf("pad: a PlayStation controller can't be opened (error %lu); it still works through XInput if a remapper provides it", GetLastError()); said = true; continue; }
        d->done = CreateEventW(nullptr, TRUE, FALSE, nullptr); logf("pad: %s over %s", ds ? "DualSense" : "DualShock 4", d->bluetooth ? "Bluetooth" : "USB"); g_devices.push_back(std::move(d));
    }
}
using XGet = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
u32 fromXInput(WORD x) {
    static const struct { WORD x; u32 b; } map[] = {{XINPUT_GAMEPAD_DPAD_UP, Up}, {XINPUT_GAMEPAD_DPAD_DOWN, Down}, {XINPUT_GAMEPAD_DPAD_LEFT, Left}, {XINPUT_GAMEPAD_DPAD_RIGHT, Right}, {XINPUT_GAMEPAD_START, Start}, {XINPUT_GAMEPAD_BACK, Select}, {XINPUT_GAMEPAD_LEFT_THUMB, L3}, {XINPUT_GAMEPAD_RIGHT_THUMB, R3}, {XINPUT_GAMEPAD_LEFT_SHOULDER, L1}, {XINPUT_GAMEPAD_RIGHT_SHOULDER, R1}, {XINPUT_GAMEPAD_A, A}, {XINPUT_GAMEPAD_B, B}, {XINPUT_GAMEPAD_X, X}, {XINPUT_GAMEPAD_Y, Y}};
    u32 o = 0; for (auto& m : map) if (x & m.x) o |= m.b; return o;
}

// ---- the game's side
struct GameState { u32 buttons; float axes[6]; };
using GetPad = bool(WINAPI*)(void*, GameState*); GetPad g_getPad = nullptr;
bool WINAPI getPad(void* reading, GameState* out) { const bool ok = g_getPad(reading, out); if (ok && out) out->buttons &= ~padHidden(); return ok; }
int hookReadings() {                                             // 1 done, 0 no pad yet, -1 not possible
    __try {
        constexpr u32 kDescriptor = 0x06791DD4;                  // the import record of GameInput.dll in 1.0.2.1; ordinal 1 is GameInputCreate
        const auto* d = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(game::base + kDescriptor);
        if (d->Name >= game::kImageSize || d->FirstThunk >= game::kImageSize || strcmp(reinterpret_cast<const char*>(game::base + d->Name), "GameInput.dll")) return -1;
        const u64 create = *reinterpret_cast<const u64*>(game::base + d->FirstThunk); if (!create || create >> 63 || (create >= game::base && create < game::base + game::kImageSize)) return -1;   // not bound
        static void** input = nullptr; if (!input && (FAILED(reinterpret_cast<HRESULT(WINAPI*)(void***)>(create)(&input)) || !input)) return -1;
        void** reading = nullptr; auto vt = [](void** o) { return static_cast<void**>(*o); };
        if (FAILED(reinterpret_cast<HRESULT(WINAPI*)(void*, u32, void*, void***)>(vt(input)[4])(input, 0x40000, nullptr, &reading)) || !reading) return 0;
        void** slot = &vt(reading)[22]; DWORD old; int r = -1;    // IGameInputReading::GetGamepadState
        if (*slot == reinterpret_cast<void*>(&getPad)) r = 1;
        else if (VirtualProtect(slot, 8, PAGE_READWRITE, &old)) { g_getPad = reinterpret_cast<GetPad>(*slot); InterlockedExchangePointer(slot, reinterpret_cast<void*>(&getPad)); VirtualProtect(slot, 8, old, &old); r = 1; }
        reinterpret_cast<ULONG(WINAPI*)(void*)>(vt(reading)[2])(reading); return r;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
}  // namespace

bool parseSony(bool dualSense, bool bluetooth, const u8* r, size_t n, State* out) {
    if (n < 12) return false; size_t sticks, buttons;
    if (r[0] == 0x01 && dualSense && !bluetooth) sticks = 1, buttons = 8;
    else if (r[0] == 0x01) sticks = 1, buttons = 5;              // DualShock 4, and the short report of either over Bluetooth
    else if (r[0] == 0x31 && dualSense) sticks = 2, buttons = 9;
    else if (r[0] == 0x11 && !dualSense) sticks = 3, buttons = 7;
    else return false;
    static const u32 hat[16] = {Up, Up | Right, Right, Down | Right, Down, Down | Left, Left, Up | Left}, face[4] = {X, A, B, Y}, more[8] = {L1, R1, 0, 0, Select, Start, L3, R3};
    State s; s.connected = s.playstation = true; s.lx = axis(r[sticks]); s.ly = -axis(r[sticks + 1]); s.buttons = hat[r[buttons] & 15];
    for (int k = 0; k < 4; ++k) if (r[buttons] >> (4 + k) & 1) s.buttons |= face[k];
    for (int k = 0; k < 8; ++k) if (r[buttons + 1] >> k & 1) s.buttons |= more[k];
    *out = s; return true;
}
State now() { std::lock_guard l(g_lock); return g_now; }
bool filtering() { return g_filtering; }
void keepFromGame() {
    static bool over = false; static double next = 0; const double t = nowSec(); if (over || t < next || !now().connected) return; next = t + 3;
    const int r = hookReadings(); if (!r) return; over = true; g_filtering = r > 0;
    logf(r > 0 ? "pad: menu buttons are kept from the game" : "pad: couldn't filter the game's input; menu presses will reach the game too");
}
void thread() {
    XGet xget = nullptr; if (HMODULE x = LoadLibraryExW(L"xinput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) xget = reinterpret_cast<XGet>(GetProcAddress(x, "XInputGetState"));
    bool slot[4]{}, wasConnected = false; double next = 0;
    for (;;) {
        const double t = nowSec(); const bool look = t >= next; if (look) { next = t + 3; scan(); }   // asking an empty XInput slot is slow, so only now and then
        for (size_t i = 0; i < g_devices.size();) if (g_devices[i]->begin()) ++i; else { logf("pad: controller disconnected"); g_devices.erase(g_devices.begin() + i); next = 0; }
        HANDLE ev[16]; DWORD n = 0; for (auto& d : g_devices) if (n < 16) ev[n++] = d->done;
        const bool anyX = slot[0] || slot[1] || slot[2] || slot[3]; const DWORD ms = anyX ? 8 : n ? 20 : 250;
        if (n) WaitForMultipleObjects(n, ev, FALSE, ms); else Sleep(ms);
        State s; auto add = [&](const State& o) { if (!o.connected) return; s.buttons |= o.buttons; if (fabsf(o.lx) + fabsf(o.ly) > fabsf(s.lx) + fabsf(s.ly)) s.lx = o.lx, s.ly = o.ly; s.connected = true; s.playstation |= o.playstation; };   // a remapped pad shows up twice: joined, one press stays one press
        for (size_t i = 0; i < g_devices.size();) if (g_devices[i]->collect()) add(g_devices[i++]->state); else { logf("pad: controller disconnected"); g_devices.erase(g_devices.begin() + i); next = 0; }
        for (DWORD k = 0; xget && k < 4; ++k) if (slot[k] || look) {
            XINPUT_STATE x{}; const bool on = xget(k, &x) == ERROR_SUCCESS; if (on && !slot[k]) logf("pad: XInput controller %lu", k + 1); slot[k] = on; if (!on) continue;
            State o; o.connected = true; o.buttons = fromXInput(x.Gamepad.wButtons); o.lx = std::max(-1.f, x.Gamepad.sThumbLX / 32767.f); o.ly = std::max(-1.f, x.Gamepad.sThumbLY / 32767.f); add(o);
        }
        { std::lock_guard l(g_lock); g_now = s; }
        if (s.connected || wasConnected) padFeed(s, nowSec()); wasConnected = s.connected;
    }
}
}  // namespace pad
