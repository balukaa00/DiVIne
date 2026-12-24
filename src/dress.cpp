// Addresses and layouts are for GTA VI 1.0.2.1. The method is Kerosene's (MIT), worked out and confirmed in the game by its authors.
//   a ped's look: +0x160 count, +0x168 -> blocks of 3 entries, 0x28 bytes each; entry -> definition {+0x50 item, +0x54 kind}
#include "dress.h"
using namespace game;

namespace {
template <class F> F fn(u32 rva) { return reinterpret_cast<F>(base + rva); }
struct Sig { u32 rva; int n; u8 b[16]; };
const Sig kSigs[] = {
    {0x0526E340, 6, {0x56,0x48,0x83,0xEC,0x20,0xE8}},                                                    // ped from its reference
    {0x00FE83B0, 12, {0x89,0xC8,0x25,0x00,0x00,0x3E,0x00,0x3D,0x00,0x00,0x06,0x00}},                     // its look
    {0x01AD8D40, 10, {0x56,0x57,0x53,0x48,0x83,0xEC,0x20,0x48,0x89,0xCE}},                               // new look list
    {0x01AD8A60, 8, {0x41,0xB0,0x02,0xE9,0xA8,0x03,0x00,0x00}},                                          // tie it to a ped
    {0x02772770, 16, {0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xEC,0xA8}}, // add an item to it
    {0x027993D0, 14, {0x41,0x56,0x56,0x57,0x53,0x48,0x81,0xEC,0x98,0x00,0x00,0x00,0x89,0xCE}},           // build it
    {0x0384FD20, 16, {0x56,0x57,0x48,0x83,0xEC,0x78,0x44,0x8B,0x01,0x49,0x81,0xF8,0xFF,0xFF,0x01,0x00}}, // built: put it on
    {0x02FA9450, 9, {0x48,0x85,0xC9,0x74,0x0E,0x8B,0x02,0x89,0x01}}, {0x02799220, 7, {0x8B,0x09,0xE9,0x99,0x92,0xFD,0xFF}},   // copy; failed: free it
    {0x013B41F0, 10, {0x48,0x85,0xC9,0x74,0x04,0x8B,0x02,0x89,0x01,0xC3}}, {0x00004380, 1, {0xC3}},      // copy; nothing
    {0x01A67930, 16, {0x56,0x57,0x55,0x53,0x48,0x83,0xEC,0x28,0x44,0x89,0xC0,0x44,0x89,0xC5,0x89,0x11}}, // a piece's key
    {0x019E4DD0, 9, {0x56,0x57,0x48,0x83,0xEC,0x28,0x48,0x89,0xCE}}, {0x007A0E80, 9, {0x56,0x57,0x48,0x83,0xEC,0x78,0x4C,0x89,0xC8}},   // is it loaded; load it
    {0x019E50C0, 16, {0x56,0x57,0x55,0x53,0x48,0x83,0xEC,0x28,0x44,0x89,0xC3,0x89,0xD6,0x89,0xCD,0xE8}}, // take a piece off
    {0x027AB720, 13, {0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x83,0xEC,0x30,0x48,0x85,0xC9}},                // take kinds off
};
constexpr u64 N_WEAR = 0x33E80177B03DA5B6;
bool g_fault = false;
bool fault(const char* what) { g_fault = true; logf("dress: %s faulted, switched off until restart", what); return false; }
bool same(const Sig& s) {
    u8 now[16]{}; if (!peek(base + s.rva, now, size_t(s.n))) return false; if (!memcmp(now, s.b, size_t(s.n))) return true;
    static const u8 nops[5] = {0x90, 0x90, 0x90, 0x90, 0x90};    // Vodka hooks the last routine's start with a jump; the game itself goes through that too
    return s.rva == 0x027AB720 && now[0] == 0xE9 && !memcmp(now + 5, nops, 5) && !memcmp(now + 10, s.b + 10, 3);
}
u64 object(const Ent* e) { __try { return fn<u64 (*)(const Ent*)>(0x0526E340)(e); } __except (EXCEPTION_EXECUTE_HANDLER) { fault("finding the ped"); return 0; } }
u64 lookOf(u32 ecs) { __try { return fn<u64 (*)(u32)>(0x00FE83B0)(ecs); } __except (EXCEPTION_EXECUTE_HANDLER) { fault("finding the look"); return 0; } }
struct Delegate { const void* ctx; u64 invoke, copy, destroy; };
struct Built { u32 ped, list; u8 flag, pad[3]; u32 ref[2]; }; static_assert(sizeof(Built) == 0x14);
int startBuild(u64 ped, const u32* items, size_t n) {            // 1 started, 0 refused, -1 fault
    __try {
        const u64 pool = *reinterpret_cast<u64*>(base + 0x0ABB6918); if (!pool) return 0;
        const u64 first = *reinterpret_cast<u64*>(pool), flags = *reinterpret_cast<u64*>(pool + 0x28); const u32 size = *reinterpret_cast<u32*>(pool + 8); if (!first || !size || !flags || ped < first) return 0;
        const u32 at = u32((ped - first) / size) & 0x1FFFF, handle = (*reinterpret_cast<u32*>(flags + u64(at) * 4) & 0xFFFE0000u) | at;
        u32 list = 0xFFFFFFFF; u8 made = 0; fn<u64 (*)(u32*, u8*, u8)>(0x01AD8D40)(&list, &made, 2); if ((list & 0xFFFF) == 0xFFFF) return 0;
        if (!fn<u8 (*)(u64, u32)>(0x01AD8A60)(ped, list)) return 0;
        for (size_t i = 0; i < n; ++i) { const u32 ref[2]{items[i], 0}; fn<u64 (*)(u32, u64, const u32*, u64, u64, u32)>(0x02772770)(list, ped, ref, 0, 0, 0); }
        const Built b{handle, list, 0, {}, {}}; const u32 failed = list;   // the game copies both
        const Delegate done{&b, base + 0x0384FD20, base + 0x02FA9450, base + 0x00004380}, no{&failed, base + 0x02799220, base + 0x013B41F0, base + 0x00004380};
        return fn<u8 (*)(u32, u8, const Delegate*, const Delegate*)>(0x027993D0)(list, 1, &done, &no) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
bool makeKey(u64 ped, u32 item, u8* k) {
    __try {
        const u64 model = *reinterpret_cast<u64*>(ped + 0x20); const u32 body = *reinterpret_cast<u32*>(model + 0x264);
        fn<u8* (*)(u8*, u32, u32, u32)>(0x01A67930)(k, item, body != 0 && body != 0xF6A70676 ? 1 : 0, 0); k[10] = 0x0F; return true;   // every level of detail
    } __except (EXCEPTION_EXECUTE_HANDLER) { return fault("making a key"); }
}
bool isLoaded(const u8* k) { __try { return fn<u8 (*)(const u8*)>(0x019E4DD0)(k) != 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return fault("the loader"); } }
void load(const u8* k) {
    alignas(16) u8 out[16]{}; alignas(16) float at[4]{}; alignas(32) Delegate none[2]{};
    __try { fn<void* (*)(u8*, const u8*, u32, const float*, const Delegate*, const Delegate*)>(0x007A0E80)(out, k, 0, at, &none[0], &none[1]); } __except (EXCEPTION_EXECUTE_HANDLER) { fault("loading"); }
}
void off(u32 ecs, u32 item) { __try { fn<void (*)(u32, u32, u32)>(0x019E50C0)(ecs, item, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { fault("taking a piece off"); } }
struct Slice { const u32* p; u32 n, pad; };
void offKinds(u64 ped, const Slice* s) { __try { fn<void (*)(u64, const Slice*, void*, u8)>(0x027AB720)(ped, s, nullptr, 0x1D); } __except (EXCEPTION_EXECUTE_HANDLER) { fault("taking kinds off"); } }
}  // namespace

namespace dress {
bool ok() {
    static int good = -1;
    if (good < 0) { good = 1; for (auto& s : kSigs) if (!same(s)) { good = 0; logf("dress: function at %08X differs: changing clothes is off", s.rva); } if (!handler(N_WEAR)) good = 0; }
    return good == 1 && !g_fault;
}
bool worn(Ent ped, std::vector<On>* out) {
    out->clear(); if (!ok()) return false; const u64 p = object(&ped); const u32 ecs = p ? rd<u32>(p + 0x9C) : 0; const u64 look = ecs ? lookOf(ecs) : 0; u32 n = 0;
    if (!look || !peek(look + 0x160, &n, 4) || n > 512) return false;
    for (u32 i = 0; i < n; ++i) { const u64 def = rd<u64>(rd<u64>(look + 0x168 + u64(i / 3) * 8) + u64(i % 3) * 0x28); u32 v[2]; if (!peek(def + 0x50, v, 8)) { out->clear(); return false; } out->push_back({v[0], v[1]}); }
    return true;
}
bool keyFor(Ent ped, u32 item, Key* k) { *k = {}; if (!ok()) return false; const u64 p = object(&ped); if (!p || !makeKey(p, item, k->b)) return false; u32 got; memcpy(&got, k->b, 4); return got == item; }
bool loaded(const Key& k) { return ok() && isLoaded(k.b); }
void request(const Key& k) { if (ok()) load(k.b); }
bool wear(Ent ped, const Key& k) { u64 lo; u32 hi; memcpy(&lo, k.b, 8); memcpy(&hi, k.b + 8, 4); return ok() && call<bool>(N_WEAR, ped, lo, hi, true); }
void takeOff(Ent ped, u32 item) { if (!ok()) return; const u64 p = object(&ped); if (const u32 ecs = p ? rd<u32>(p + 0x9C) : 0) off(ecs, item); }
void clear(Ent ped, const std::vector<u32>& kinds) { if (!ok() || kinds.empty()) return; const Slice s{kinds.data(), u32(kinds.size()), 0}; if (const u64 p = object(&ped)) offKinds(p, &s); }
const char* build(Ent ped, const std::vector<u32>& items) {
    if (!ok()) return "Changing clothes isn't available"; const u64 p = object(&ped); if (!p) return "No character right now";
    const int r = startBuild(p, items.data(), items.size()); if (r < 0) fault("dressing"); return r > 0 ? nullptr : r < 0 ? "Changing clothes faulted and is off until restart" : "The game wouldn't change the clothes right now";
}
bool keep(Ent ped, u32 character) {                              // the game holds two: a fixed slot and the character's current outfit
    const u32 outfit = call<u32>(0x191BF9A5317725A0, character, false); bool both = outfit != 0;
    for (int i = 0; i < 2 && both; ++i) {
        const int list = call<int>(0xF3C87E2F9F2FF6B1); if ((list & 0xFFFF) == 0xFFFF || !list) return false;
        both = call<bool>(i ? 0x01905CE10F8F2159 : 0xC4A66B60B1AB2291, ped, list) && call<bool>(0xFE3B247C095DE5E5, character, list, i ? outfit : 0x3DB5F65Au);
        call(0x8D7FC24751107432, list);
    }
    return both;
}
}  // namespace dress
