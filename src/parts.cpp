// Function addresses and layouts are for GTA VI 1.0.2.1 only. How parts are listed, added and removed comes from the
// MIT-licensed ViceHook, Kerosene (ACDevkit) and VISE (letilav0) projects, re-checked against the executable; see licenses/.
#include "parts.h"
#include <algorithm>
using namespace game;

namespace parts {
namespace {
constexpr u64 N_FIT_PART = 0xF8D9720AB9633C40, N_REMOVE_PART = 0xBAF45734DD937C4E, N_PAINT_RGB = 0xCC9674C536710C5C, N_ENTITY_MODEL = 0x6DEF2C9A2589560C, N_ENTITY_EXISTS = 0xD1F0E9882BD42914;
constexpr u32 kVehicle = 0x00D35050, kComponent = 0x04E68150, kApply = 0x03D1E560, kRemove = 0x03D1E200, kLock = 0x00004B40, kUnlock = 0x04D9DAB0, kLockAt = 0x0AAD44E0;
constexpr u32 kSlots = 0x03816DB0, kOptions = 0x03817190, kFree = 0x04D9C130, kInSlot = 0x01244DC0, kCatalogue = 0x0AB83EB8, kRecords = 0x0AB83EC0;
constexpr u32 kVisual = 0x04EC8C40, kPlateData = 0x0037D880, kSetPlate = 0x038A34C0, kPlateText = 0x012941F0, kDrawPlate = 0x03D3B2B0;
constexpr u32 kCount = 0x304, kList = 0x308, kComing = 0x288, kGoing = 0x290, kMax = 4096;
template <class F> F fn(u32 rva) { return reinterpret_cast<F>(base + rva); }

struct Sig { u32 rva; u8 b[12]; };
const Sig kSigs[] = {
    {kVehicle,   {0x56,0x48,0x83,0xEC,0x20,0xE8,0x76,0x22,0x70,0xFF,0x48,0x85}}, {kComponent, {0x89,0xC8,0x25,0x00,0x00,0x3E,0x00,0x3D,0x00,0x00,0x04,0x00}},
    {kApply,     {0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53}}, {kRemove,    {0x41,0x57,0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x83,0xEC,0x68}},
    {kLock,      {0x41,0x57,0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x83,0xEC,0x28}}, {kUnlock,    {0x48,0x8B,0x01,0xFF,0x49,0x10,0x75,0x2A,0x49,0xB8,0x00,0x00}},
    {kSlots,     {0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53}}, {kOptions,   {0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53}},
    {kFree,      {0xE9,0x1B,0x00,0x00,0x00,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC}}, {kInSlot,    {0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48}},
    {kVisual,    {0x89,0xC8,0x25,0x00,0x00,0x3E,0x00,0x3D,0x00,0x00,0x04,0x00}}, {kPlateData, {0x48,0x83,0xE1,0xF0,0x48,0x8B,0x41,0x28,0x48,0x85,0xC0,0x74}},
    {kSetPlate,  {0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x83}}, {kPlateText, {0x48,0x8B,0x81,0x88,0x00,0x00,0x00,0x48,0x8D,0x91,0x80,0x00}},
    {kDrawPlate, {0x48,0x83,0xE1,0xF0,0x48,0x8B,0x41,0x28,0x48,0x85,0xC0,0x74}},
};
bool usable() {
    static int ok = -1;
    if (ok < 0) { ok = 1; for (const Sig& s : kSigs) { u8 now[12]{}; if (!peek(base + s.rva, now, 12) || memcmp(now, s.b, 12)) { logf("function at %08X differs: vehicle parts are off", s.rva); ok = 0; } } }
    return ok == 1;
}
// A call that faulted once is never made again.
enum Part { Edit, Lists, Slot, Plate, kParts }; bool g_off[kParts];
bool on(Part p) { return usable() && !g_off[p]; }
void faulted(Part p) { static const char* const n[] = {"changing parts", "part lists", "slot reading", "plates"}; g_off[p] = true; logf("parts: %s faulted and is off until the game restarts", n[p]); }

u32 ecsOf(Ent v, u64* object = nullptr) {
    __try { const u64 o = fn<u64 (*)(const Ent*)>(kVehicle)(&v); if (object) *object = o; return o ? *reinterpret_cast<u32*>(o + 0x9C) : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
u64 componentOf(Ent v) {
    const u32 id = ecsOf(v); if (!id) return 0;
    __try { return fn<u64 (*)(u32)>(kComponent)(id); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}

// ---- the game's catalogue: records of {+0x10 details (slot at +0x0C), +0x19 "may be added alone", +0x20 id}
std::unordered_map<u32, u64> g_record;
bool loadCatalogue() {
    if (!g_record.empty()) return true;
    const u64 cat = rd<u64>(base + kCatalogue), at = rd<u64>(base + kRecords); const u32 n = rd<u32>(cat + 0x14); const u64 offs = rd<u64>(cat + 0x18);
    if (!cat || !at || !n || n > 262144 || !offs) return false;
    std::vector<u32> o(n); if (!peek(offs, o.data(), n * 4ull)) return false;
    g_record.reserve(n); for (u32 x : o) if (x) if (const u32 id = rd<u32>(at + x + 0x20)) g_record.emplace(id, at + x);
    logf("parts: %zu in the game's catalogue", g_record.size()); return !g_record.empty();
}
u64 recordOf(u32 id) {
    if (!loadCatalogue()) return 0;
    for (int again = 0; again < 2; ++again) {
        const auto it = g_record.find(id); if (it != g_record.end() && rd<u32>(it->second + 0x20) == id) return it->second;
        if (it == g_record.end()) return 0;
        g_record.clear(); if (!loadCatalogue()) return 0;        // the game moved its records
    }
    return 0;
}
bool catalogue(std::unordered_map<u32, u32>* slotOf) {
    if (!usable() || !loadCatalogue()) return false;
    slotOf->clear(); slotOf->reserve(g_record.size());
    for (auto& [id, rec] : g_record) if (const u64 d = rd<u64>(rec + 0x10)) if (const u32 s = rd<u32>(d + 0x0C)) slotOf->emplace(id, s);
    return true;
}

// ---- what is on the vehicle: its list, minus what is about to come off, plus what is about to go on
bool readIds(u64 list, u32 n, std::vector<u32>* out) {
    if (!n) return true;
    std::vector<u64> r(n); if (n > kMax || !peek(list, r.data(), n * 8ull)) return false;
    for (u64 p : r) if (p) if (const u32 id = rd<u32>(p + 0x20)) out->push_back(id);
    return true;
}
bool waiting(u64 comp, u32 at, std::vector<u32>* out) { const u64 o = rd<u64>(comp + at); return !o || readIds(o + 0x10, rd<u32>(o + 0x0C), out); }
bool fitted(Ent v, std::vector<u32>* out) {
    out->clear(); if (!usable()) return false;
    const u64 c = componentOf(v); if (!c) return false;
    std::vector<u32> now, going; if (!readIds(rd<u64>(c + kList), rd<u32>(c + kCount), &now) || !waiting(c, kGoing, &going)) return false;
    for (u32 id : now) if (std::find(going.begin(), going.end(), id) == going.end() && std::find(out->begin(), out->end(), id) == out->end()) out->push_back(id);
    now.clear(); waiting(c, kComing, &now);
    for (u32 id : now) if (std::find(out->begin(), out->end(), id) == out->end()) out->push_back(id);
    return true;
}

// ---- lists a mod shop shows
struct GameList { u32 capacity, count; u64 data, spare[2]; };
int askList(u32 ecs, u32 slot, u32* out, int cap) {
    GameList l{};
    __try {
        if (slot) fn<void (*)(u32, u32, GameList*)>(kOptions)(ecs, slot, &l); else fn<void (*)(u32, GameList*)>(kSlots)(ecs, &l);
        int n = 0; if (l.data) { for (; n < int(l.count) && n < cap; ++n) out[n] = reinterpret_cast<u32*>(l.data)[n]; fn<void (*)(u64)>(kFree)(l.data); }
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
bool list(Ent v, u32 slot, std::vector<u32>* out) {
    out->clear(); const u32 ecs = on(Lists) ? ecsOf(v) : 0; if (!ecs) return false;
    out->resize(1024); const int n = askList(ecs, slot, out->data(), 1024);
    if (n < 0) { out->clear(); faulted(Lists); return false; }
    out->resize(n); return true;
}
bool slots(Ent v, std::vector<u32>* out) { return list(v, 0, out); }
bool options(Ent v, u32 slot, std::vector<u32>* out) { return slot && list(v, slot, out); }
int askSlot(u32 ecs, u32 slot, u32* out) { __try { fn<void (*)(u32*, u32, u32)>(kInSlot)(out, ecs, slot); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
u32 inSlot(Ent v, u32 slot) {                                    // the game answers with the slot itself when it can't tell
    u32 id = 0; const u32 ecs = on(Slot) ? ecsOf(v) : 0; if (!ecs) return 0;
    if (askSlot(ecs, slot, &id) < 0) { faulted(Slot); return 0; }
    return id == slot ? 0 : id;
}

// ---- changing them. The game only takes a part on or off when its record says it may stand alone, which the pieces
// of a paint or a trim don't. So those records say so for the length of the one call, under the lock natives use.
struct Mark { u8* at; u8 was; }; Mark g_marks[kMax + 1]; int g_marked = 0;
void mark(u64 rec) {
    u8* p = reinterpret_cast<u8*>(rec + 0x19); if (!rec || *p == 1 || g_marked > int(kMax)) return;
    MEMORY_BASIC_INFORMATION m; if (!VirtualQuery(p, &m, sizeof m) || !(m.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE))) return;
    g_marks[g_marked++] = {p, *p}; *p = 1;
}
int edit(u64 comp, u64 rec, u32 id, bool adding) {
    int ok = -1; fn<void (*)(u64)>(kLock)(base + kLockAt);
    __try {
        __try {
            if (adding) {
                const bool whole = *reinterpret_cast<u8*>(rec + 0x19) == 1; const u32 n = *reinterpret_cast<u32*>(comp + kCount); u64* l = *reinterpret_cast<u64**>(comp + kList);
                for (u32 i = 0; i < n && n <= kMax; ++i) mark(l[i]);
                fn<void (*)(u64, u64, u32, u8)>(kApply)(comp, rec, 0, whole);
            } else { mark(rec); fn<void (*)(u64, u32, u32)>(kRemove)(comp, id, 0); }
            ok = 1;
        } __finally { while (g_marked) { --g_marked; *g_marks[g_marked].at = g_marks[g_marked].was; } }
    } __except (EXCEPTION_EXECUTE_HANDLER) { ok = -1; }
    fn<void (*)(u64)>(kUnlock)(base + kLockAt); return ok;
}
bool change(Ent v, u32 id, bool adding) {
    const u64 rec = on(Edit) ? recordOf(id) : 0, comp = rec ? componentOf(v) : 0;
    if (comp) { if (edit(comp, rec, id, adding) > 0) return true; faulted(Edit); return false; }
    if (!handler(adding ? N_FIT_PART : N_REMOVE_PART)) return false;
    if (adding) call(N_FIT_PART, v, id, false); else call(N_REMOVE_PART, v, id);   // the mod shop's own way, for parts this can't find
    return true;
}
bool add(Ent v, u32 id) { return change(v, id, true); }
bool remove(Ent v, u32 id) { return change(v, id, false); }

bool rgb(u32 id, u32* out) {
    alignas(16) int c[3][4]{}; if (!call<bool>(N_PAINT_RGB, id, &c[0][0], &c[1][0], &c[2][0])) return false;
    for (auto& x : c) if (x[0] < 0 || x[0] > 255) return false;
    *out = u32(c[0][0]) << 16 | u32(c[1][0]) << 8 | u32(c[2][0]); return true;
}
int writePlate(u32 ecs, const char* text) {                      // 1 done, 0 nothing to write on, -1 fault
    __try {
        const u64 vis = fn<u64 (*)(u32)>(kVisual)(ecs), owner = vis ? *reinterpret_cast<u64*>(vis + 8) : 0, data = owner ? fn<u64 (*)(u64)>(kPlateData)(owner) : 0;
        if (!data || !*reinterpret_cast<u64*>(data + 0x88)) return 0;   // no plate font: this vehicle has no plate
        fn<int (*)(u64, const char*, int, int)>(kSetPlate)(data, text, 0, 8); fn<void (*)(u64, u64)>(kDrawPlate)(owner, data);
        const char* now = fn<const char* (*)(u64)>(kPlateText)(data); const u64 comp = fn<u64 (*)(u32)>(kComponent)(ecs);
        if (now && comp) { memcpy(reinterpret_cast<void*>(comp + 0x508), now, 8); *reinterpret_cast<u8*>(comp + 0x510) |= 1; }
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
const char* plate(Ent v, const char* text) {
    const u32 ecs = on(Plate) ? ecsOf(v) : 0; if (!ecs) return "Plates can't be changed right now";
    const int r = writePlate(ecs, text); if (r < 0) faulted(Plate);
    return r > 0 ? nullptr : r ? "The game refused that plate" : "This vehicle has no plate to write on";
}
int readPlate(u32 ecs, char* out) {
    __try {
        const u64 vis = fn<u64 (*)(u32)>(kVisual)(ecs), owner = vis ? *reinterpret_cast<u64*>(vis + 8) : 0, data = owner ? fn<u64 (*)(u64)>(kPlateData)(owner) : 0;
        if (!data || !*reinterpret_cast<u64*>(data + 0x88)) return 0;
        const char* now = fn<const char* (*)(u64)>(kPlateText)(data); int n = 0; for (; now && n < 8 && now[n] >= ' ' && now[n] < 127; ++n) out[n] = now[n]; out[n] = 0; return n > 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
bool plateOf(Ent v, char out[9]) { const u32 ecs = on(Plate) ? ecsOf(v) : 0; const int r = ecs ? readPlate(ecs, out) : 0; if (r < 0) faulted(Plate); return r > 0; }
u64 model(Ent v) { return call<u64>(N_ENTITY_MODEL, v); }
bool exists(Ent v) { return v && call<bool>(N_ENTITY_EXISTS, v); }
}  // namespace

Api api{exists, catalogue, fitted, slots, options, inSlot, add, remove, rgb, model, plate, plateOf};
bool checkSignatures() { return usable(); }
}  // namespace parts
