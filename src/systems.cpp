// Function addresses and object layouts are for GTA VI 1.0.2.1 only. Methods come from the MIT-licensed
// Kerosene (ACDevkit) and VISE (letilav0) projects, re-checked against the executable; see licenses/.
#include "systems.h"
#include <algorithm>
#include <mutex>
#include <intrin.h>
using namespace game;

namespace sys {
namespace {
template <class F> F fn(u32 rva) { return reinterpret_cast<F>(base + rva); }

struct Sig { u32 rva; u8 b[12]; };
const Sig kSigs[] = {
    {0x00B7CA60, {0x48,0x83,0xEC,0x48,0x48,0x8D,0x44,0x24,0x40,0x4C,0x8D,0x5C}},   // wallet HUD update
    {0x00B7C910, {0x48,0x83,0xEC,0x28,0x48,0x8B,0x05,0x1D,0xA5,0xFD,0x09,0x48}},   // bank balance
    {0x00B7C990, {0x48,0x83,0xEC,0x28,0x48,0x8B,0x05,0x9D,0xA4,0xFD,0x09,0x48}},   // stash balance
    {0x00B7C9E0, {0x48,0x83,0xEC,0x28,0x48,0x8B,0x05,0x4D,0xA4,0xFD,0x09,0x48}},   // cash balance
    {0x00B7CA30, {0x48,0x83,0xEC,0x28,0x48,0x8B,0x05,0xFD,0xA3,0xFD,0x09,0x48}},   // total balance
    {0x00129270, {0x48,0x89,0xD0,0x48,0x85,0xD2,0x74,0x0A,0x89,0xCA,0x48,0x89}},   // inventory ready
    {0x03338D40, {0x56,0x48,0x8B,0x05,0x58,0xE8,0x87,0x07,0x48,0x85,0xC0,0x74}},   // currency definition
    {0x02EB7360, {0x41,0x56,0x56,0x57,0x53,0x48,0x81,0xEC,0xF8,0x00,0x00,0x00}},   // for each bucket
    {0x02EB6CA0, {0x56,0x57,0x66,0x85,0xD2,0x74,0x6D,0x0F,0xB7,0xD2,0xC1,0xE2}},   // item lookup
    {0x008D04C0, {0x48,0x85,0xC9,0x74,0x08,0xC5,0xF8,0x10,0x02,0xC5,0xF8,0x11}},   // callback copy
    {0x00004380, {0xC3,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC}},   // no-op
    {0x050AB0D0, {0x48,0x83,0xEC,0x28,0xE8,0x17,0x00,0x00,0x00,0x48,0x85,0xC0}},   // entity from handle
    {0x0526E340, {0x56,0x48,0x83,0xEC,0x20,0xE8,0x86,0x8F,0x1C,0xFB,0x48,0x85}},   // entity from reference
    {0x011FC930, {0x4D,0x85,0xC9,0x0F,0x8F,0xA7,0x7E,0xCC,0x01,0x8B,0x05,0x41}},   // pay
    {0x02EC2410, {0x48,0x83,0xEC,0x28,0x89,0xD0,0x48,0x8D,0x54,0x24,0x27,0x44}},   // new transaction
    {0x008F8C70, {0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81}},   // find slots
    {0x02EBA520, {0x41,0x57,0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x81,0xEC,0x48}},   // make change
    {0x015A4F20, {0x41,0x56,0x56,0x57,0x53,0x48,0x81,0xEC,0x18,0x02,0x00,0x00}},   // add change
    {0x00BFE920, {0x41,0x57,0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xEC,0x20,0x48}},   // free change
    {0x00DAABA0, {0x56,0x57,0x53,0x48,0x83,0xEC,0x20,0x48,0x89,0xD6,0x49,0x8B}},   // commit
    {0x04D9C130, {0xE9,0x1B,0x00,0x00,0x00,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC}},   // free
};
bool sigsOk() {
    static int ok = -1;
    if (ok < 0) {
        ok = 1;
        for (const Sig& s : kSigs) { u8 now[12]{}; if (!peek(base + s.rva, now, 12) || memcmp(now, s.b, 12)) { logf("function at %08X differs: money is off", s.rva); ok = 0; } }
    }
    return ok == 1;
}

// ------------------------------------------------------------------ async create tasks
constexpr u64 kVehicleTask = 0xB160382E3F59FF92, kPedTask = 0x50C400F33D4A0D55;
bool inImage(u64 p) { return p >= base && p < base + kImageSize; }
bool isProgram(u64 p) { const u32 n = rd<u32>(p + 0x144); return n > 0 && n <= 512 && rd<u64>(rd<u64>(p + 0x148)) != 0; }
u64 askProgram(u64 f, u64 thread) { __try { return reinterpret_cast<u64 (*)(u64)>(f)(thread); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
u64 programFn() { const u64 vt = rd<u64>(cur.thread); const u64 f = inImage(vt) ? rd<u64>(vt + 0x20) : 0; return inImage(f) ? f : 0; }

// The runtime type token of a task type inside a script program's type tables, 0 when it has none.
u32 tokenFor(u64 prog, u64 type) {
    struct K { u64 p, t; u32 tok; }; static std::vector<K> known;
    for (auto& k : known) if (k.p == prog && k.t == type) return k.tok;
    u32 tok = 0; const u64 tab = rd<u64>(prog + 0x148); const u32 n = std::min<u32>(rd<u32>(prog + 0x144), 64);
    for (u32 i = 0; i < n && !tok; ++i) {
        const u64 e = tab + i * 24ull, recs = rd<u64>(rd<u64>(e) + 0x30); const u32 lo = rd<u32>(e + 0x10), hi = rd<u32>(e + 0x14);
        if (!recs || hi <= lo || hi - lo > 200000) continue;
        for (u32 t = lo; t < hi; ++t) { u64 v; if (!peek(recs + u64(t - lo) * 136 + 0x10, &v, 8)) break; if (v == type) { tok = t; break; } }
    }
    if (known.size() > 256) known.clear();
    known.push_back({prog, type, tok}); return tok;
}
u64 lenderFor(u64 prog, u64 type) {                              // an imported program that does know the type
    std::vector<u64> seen{prog};
    for (size_t q = 0; q < seen.size() && q < 64; ++q) {
        const u64 tab = rd<u64>(seen[q] + 0x148); const u32 n = std::min<u32>(rd<u32>(seen[q] + 0x144), 512);
        for (u32 i = 0; i < n; ++i) {
            const u64 p = rd<u64>(tab + i * 24ull);
            if (!p || std::find(seen.begin(), seen.end(), p) != seen.end() || !isProgram(p)) continue;
            if (tokenFor(p, type)) return p;
            seen.push_back(p);
        }
    }
    return 0;
}
struct Lend {                                                    // swaps the thread's current program for one call
    u64 at = 0, was = 0;
    bool begin(u64 lender) {
        const u64 f = programFn(), own = f ? askProgram(f, cur.thread) : 0;
        if (!own) return false;
        auto tryAt = [&](u64 a) {
            if (rd<u64>(a) != own || !poke(a, &lender, 8)) return false;
            if (askProgram(f, cur.thread) == lender) { at = a; was = own; return true; }
            poke(a, &own, 8); return false;
        };
        static int first = -1, second = -1;
        auto block = [&](int off) { const u64 p = rd<u64>(cur.thread + off); return p && p != cur.thread && p != own && !inImage(p) && readable(p, 0x100) && !isProgram(p) ? p : 0; };
        if (first >= 0) if (const u64 p = second < 0 ? cur.thread : block(first)) if (tryAt(p + (second < 0 ? first : second))) return true;
        for (int i = 0; i < 0x100; i += 8) {
            const int off = i == 0 ? 0x48 : i == 0x48 ? 0 : i;
            if (!off) continue;
            if (const u64 p = block(off)) for (int s = 0; s < 0x100; s += 8) if (tryAt(p + s)) { first = off; second = s; return true; }
        }
        for (int off = 8; off < 0x400; off += 8) if (tryAt(cur.thread + off)) { first = off; second = -1; return true; }
        return false;
    }
    ~Lend() { if (at) poke(at, &was, 8); }
};
bool pin(u64* holder, u64 task) { __try { fn<void (*)(void*, void*)>(0x381A110)(holder, reinterpret_cast<void*>(task)); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
void unpin(u64* holder) { __try { fn<void (*)(void*, void*)>(0x205D410)(holder, nullptr); } __except (EXCEPTION_EXECUTE_HANDLER) {} }
u64 pinned(u32 handle) {
    const u64 heap = rd<u64>(cur.tls + 0x1470), slots = rd<u64>(heap + 0x1610); const u32 stride = rd<u32>(heap + 0x161C);
    return slots && stride ? rd<u64>(slots + u64((handle >> 4) & 0xFFFFFF) * stride) & 0x00FFFFFFFFFFFFFFull : 0;
}
const char* callWithToken(u64 native, Args& a, u64 type, u64* task) {   // appends the token as the last argument
    const u64 f = programFn(), prog = f ? askProgram(f, cur.thread) : 0;
    if (!prog) return "script program not found";
    u32 tok = tokenFor(prog, type); u64 lender = 0;
    if (!tok) { lender = lenderFor(prog, type); tok = lender ? tokenFor(lender, type) : 0; }
    if (!tok) return "the running script can't create this";
    Lend lend;
    if (lender && !lend.begin(lender)) return "couldn't borrow a script program";
    a.v[a.n++] = tok;
    alignas(32) u64 ret[8]{};
    if (!invoke(native, a, ret)) return "the game refused the call";
    *task = ret[0];
    return readable(*task, 0x40) ? nullptr : "the game returned no task";
}
Task finish(u64 task, Done done) {
    alignas(16) u64 holder[4]{};
    if (!pin(holder, task) || !u32(holder[0])) { done({}, "couldn't track the task"); co_return; }
    const double until = nowSec() + 15;
    while (nowSec() < until) {
        u64 q[8]{};
        if (const u64 at = pinned(u32(holder[0])); at && peek(at, q, 64) && ((q[2] >> 16) & 0xFF) == 5) {
            unpin(holder);
            if (q[4] || !q[5]) done({}, "the game refused it"); else done({q[5], q[6]}, nullptr);
            co_return;
        }
        co_await wait{};
    }
    unpin(holder); done({}, "timed out");
}
}  // namespace

void spawnVehicle(u64 key, V3 pos, float heading, Done done) {
    Args a; u64 c[13]{key, 0, 0, 0xFFFFFFFF00000000ull};
    memcpy(&c[4], &pos, 12); memcpy(&c[6], &heading, 4); c[7] = 0x10100; c[10] = 0xBF80000000000000ull;
    memcpy(a.v, c, sizeof c); a.n = 13;
    u64 task = 0;
    if (const char* e = callWithToken(0xE964952958DEF7B3, a, kVehicleTask, &task)) return done({}, e);
    start(finish(task, std::move(done)));
}
void spawnPed(u64 key, V3 pos, float heading, Done done) {
    pos.w = 0;
    Args a; u64 c[13]{key, 0, 0, 0, 1, 0, 1, 0, 0, u32(-15793149), 1, 0, 0};
    memcpy(&c[1], &pos, 16); memcpy(&c[3], &heading, 4);
    memcpy(a.v, c, sizeof c); a.n = 13;
    u64 task = 0;
    if (const char* e = callWithToken(0x84FAC91ED5FE7B56, a, kPedTask, &task)) return done({}, e);
    start(finish(task, std::move(done)));
}
bool giveItem(Ent ped, u32 item, int count) {
    Args a; const u64 c[9]{ped.a, ped.b, 0, 0, item, u64(u32(count)) | 0xFFFFFFFF00000000ull, 0xE4DF46D5ull << 32, 1, 0};
    memcpy(a.v, c, sizeof c); a.n = 9;
    u64 task = 0;
    if (const char* e = callWithToken(0xF6B90B9A3B4F8493, a, kVehicleTask, &task)) { logf("give %08X: %s", item, e); return false; }
    return true;
}

// ------------------------------------------------------------------ money
namespace {
constexpr u32 kCashItem = 0x7C407083, kReason = 0xBC9403C8;
constexpr u32 kWallet = 0x96F2DE61, kBank = 0x545AA73A;
bool g_moneyFault = false;

struct Items { u64 v[8]; u32 n; };
struct alignas(16) Callback { void* payload[10]; void* invoke; void* copy; void* destroy; };
static_assert(offsetof(Callback, invoke) == 0x50);
struct alignas(16) SlotList { u32 capacity, count; u8* data; u8 own[4 * 0x38]; };

u32 __fastcall collect(void* payload, u64 element, u32 variant) {
    Items* out = *static_cast<Items**>(payload);
    const u64 item = fn<u64 (*)(u64, u16, u32, u32)>(0x02EB6CA0)(*reinterpret_cast<u64*>(element + 8), *reinterpret_cast<u16*>(element + 0x10), kCashItem, variant);
    if (item && out->n < 8) out->v[out->n++] = item;
    return 1;
}
bool bal(u32 rva, i64* out) { __try { *out = fn<i64 (*)()>(rva)(); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
void hudUpdate(i64 t, i64 c, i64 s, i64 b) { __try { fn<void (*)(i64, i64, i64, i64)>(0x00B7CA60)(t, c, s, b); } __except (EXCEPTION_EXECUTE_HANDLER) {} }
u64 playerInventory() {
    const u64 info = rd<u64>(base + 0x0AB56E38); const u32 h = info ? rd<u32>(info + 0x9C) : 0;
    if (!h) return 0;
    __try { return fn<u64 (*)(u32)>(0x050AB0D0)(h); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
int ready(u64 inv) { __try { return fn<u32 (*)(u32, u64)>(0x00129270)(*reinterpret_cast<u32*>(inv + 0xC), *reinterpret_cast<u64*>(inv + 0x10)) ? 1 : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
bool walk(u64 inv, u32 bucket, Items* out) {
    __try {
        void* def = fn<void* (*)(u32)>(0x03338D40)(bucket);
        if (!def) return true;
        Callback cb{}; cb.payload[0] = out; cb.invoke = &collect;
        cb.copy = reinterpret_cast<void*>(base + 0x008D04C0); cb.destroy = reinterpret_cast<void*>(base + 0x00004380);
        fn<void (*)(u64, void*, void*)>(0x02EB7360)(inv, def, &cb);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
int payCash(u64 query, i64 amount) {                             // 1 taken, 0 refused, -1 fault
    __try {
        const u32 none = *reinterpret_cast<u32*>(base + 0x0AB3CD80); u32 tx = none; const u8 flags = 0;
        fn<void (*)(u64, u32*, u32, i64, u32, const u8*)>(0x011FC930)(query, &tx, kCashItem, amount, kReason, &flags);
        return tx != none;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
int payBank(u64 query, i64 amount, i64* paid) {                  // a deposit booked through the bank's own slots
    __try {
        void* def = fn<void* (*)(u32)>(0x03338D40)(kBank);
        if (!def) return 0;
        const u32 none = *reinterpret_cast<u32*>(base + 0x0AB3CD80); u32 id = none;
        u64 tx = fn<u64 (*)(u64, u32, u8, u32)>(0x02EC2410)(query, kReason, 0, 0);
        if (!tx) return 0;
        SlotList slots; slots.capacity = 4; slots.count = 0; slots.data = slots.own;
        const bool found = fn<u8 (*)(u64, u32, i64, SlotList*, void*, void*)>(0x008F8C70)(query, kCashItem, amount, &slots, def, nullptr) != 0;
        for (u32 k = 0; found && slots.data && k < slots.count && k < 64; ++k) {
            const u8* s = slots.data + k * 0x38; const u32 slot = *reinterpret_cast<const u32*>(s + 0x30); const i64 part = *reinterpret_cast<const i64*>(s + 0x20);
            if (!slot || !*reinterpret_cast<const u64*>(s) || !*reinterpret_cast<const u64*>(s + 8) || part <= 0) continue;
            alignas(16) u8 change[0x200]{}, item[16]; memcpy(item, reinterpret_cast<void*>(base + 0x0ABB6900), 16);
            fn<void (*)(void*, u32, i64, const u8*, u32, u8, u32, const u8*, u64, u8)>(0x02EBA520)(change, kCashItem, part, s, slot, 0, kReason, item, 0, 1);
            fn<void (*)(u64, void*, u8)>(0x015A4F20)(tx, change, 0);
            fn<void (*)(void*)>(0x00BFE920)(change);
            *paid += part;
        }
        if (*reinterpret_cast<u32*>(tx + 0x16C)) fn<void (*)(u64, u32*, u64*)>(0x00DAABA0)(query, &id, &tx);
        else (*reinterpret_cast<void (***)(u64, u32)>(tx))[3](tx, 1);
        if (slots.data && slots.data != slots.own) fn<void (*)(void*)>(0x04D9C130)(slots.data);
        return id != none;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
const char* faulted() { g_moneyFault = true; logf("money: fault, switched off until restart"); return "Money faulted and is off until restart"; }
const char* open(u64* inv) {
    if (g_moneyFault) return "Money is off until restart";
    if (!sigsOk()) return "Not available on this build";
    *inv = playerInventory();
    if (!*inv) return "No player character right now";
    const int r = ready(*inv);
    return r < 0 ? faulted() : r ? nullptr : "Inventory isn't ready yet";
}
}  // namespace

bool checkSignatures() { return sigsOk(); }
Balance balance() {
    Balance b; if (g_moneyFault || !sigsOk() || !playerInventory()) return b;
    if (!bal(0x00B7C9E0, &b.cash) || !bal(0x00B7C910, &b.bank)) faulted();
    return b;
}
const char* addCash(i64 amount) {
    u64 inv = 0; if (const char* e = open(&inv)) return e;
    if (amount <= 0) return "Enter an amount above zero";
    const int r = payCash(rd<u64>(inv + 0x198), amount);
    return r < 0 ? faulted() : r ? nullptr : "The game refused the payment (the wallet may be full)";
}
const char* addBank(i64 amount) {
    u64 inv = 0; if (const char* e = open(&inv)) return e;
    if (amount <= 0) return "Enter an amount above zero";
    i64 paid = 0; const int r = payBank(rd<u64>(inv + 0x198), amount, &paid);
    return r < 0 ? faulted() : r && paid ? nullptr : "The account has no room for that right now";
}
const char* setCash(i64 target) {
    u64 inv = 0; if (const char* e = open(&inv)) return e;
    if (target < 1) return "The wallet has to keep at least $1";
    i64 now = 0; if (!bal(0x00B7C9E0, &now)) return faulted();
    if (target > now) return addCash(target - now);              // credits go through a real transaction
    Items it{}; if (!walk(inv, kWallet, &it)) return faulted();
    if (!it.n) return "The wallet is empty: add cash first";
    const u64 item = it.v[0], def = rd<u64>(item + 0x38); const i64 have = rd<i64>(item + 0x18), want = have - (now - target);
    if (rd<u32>(def + 8) != kCashItem || have < 0 || want < 1) return "The wallet couldn't be read safely";
    if (!poke(item + 0x18, &want, 8)) return faulted();
    i64 c = 0, b = 0, s = 0, t = 0;
    if (bal(0x00B7C9E0, &c) && bal(0x00B7C910, &b) && bal(0x00B7C990, &s) && bal(0x00B7CA30, &t)) hudUpdate(t, c, s, b);
    return nullptr;
}

// ------------------------------------------------------------------ clothes
namespace {
bool g_clothesFault = false;
u64 inventoryOf(const Ent* ped) { __try { const u64 e = fn<u64 (*)(const Ent*)>(0x0526E340)(ped); const u32 h = e ? *reinterpret_cast<u32*>(e + 0x9C) : 0; return h ? fn<u64 (*)(u32)>(0x050AB0D0)(h) : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
int bookPieces(u64 query, const u32* ids, int n, const u64* wardrobe, int* added, int* noRoom, int* looked) {   // wardrobe null: any place that takes it. 1 done, 0 refused, -1 fault
    __try {
        const u32 none = *reinterpret_cast<u32*>(base + 0x0AB3CD80); u32 id = none; const u64 turned[2]{wardrobe ? _rotl64(wardrobe[0], 32) : 0, wardrobe ? _rotl64(wardrobe[1], 32) : 0};   // the slot search writes ids with the halves swapped
        u64 tx = fn<u64 (*)(u64, u32, u8, u32)>(0x02EC2410)(query, kReason, 0, 0); if (!tx) return 0;
        for (; *looked < n && *looked < 100 && *added < 25; ++*looked) {
            const u32 piece = ids[*looked]; SlotList slots; slots.capacity = 4; slots.count = 0; slots.data = slots.own; alignas(16) u8 slot[0x38]{}; u32 type = 0;
            const bool found = fn<u8 (*)(u64, u32, i64, SlotList*, void*, void*)>(0x008F8C70)(query, piece, 1, &slots, nullptr, nullptr) != 0;
            for (u32 k = 0; found && slots.data && k < slots.count && k < 64 && !type; ++k) {   // only this character's wardrobe, and only where one more fits
                const u8* s = slots.data + k * 0x38; const u64* o = reinterpret_cast<const u64*>(s);
                if (*reinterpret_cast<const i64*>(s + 0x20) > 0 && (wardrobe == nullptr ? o[0] && o[1] : (o[0] == turned[0] && o[1] == turned[1]) || (o[0] == wardrobe[0] && o[1] == wardrobe[1]))) { type = *reinterpret_cast<const u32*>(s + 0x30); memcpy(slot, s, sizeof slot); }
            }
            if (slots.data && slots.data != slots.own) fn<void (*)(void*)>(0x04D9C130)(slots.data);
            if (!type) { ++*noRoom; continue; }
            alignas(16) u8 change[0x200]{}, item[16]; memcpy(item, reinterpret_cast<void*>(base + 0x0ABB6900), 16);
            fn<void (*)(void*, u32, i64, const u8*, u32, u8, u32, const u8*, u64, u8)>(0x02EBA520)(change, piece, 1, slot, type, 0, kReason, item, 0, 1);
            fn<void (*)(u64, void*, u8)>(0x015A4F20)(tx, change, 0); fn<void (*)(void*)>(0x00BFE920)(change); ++*added;
        }
        if (!*reinterpret_cast<u32*>(tx + 0x16C)) { (*reinterpret_cast<void (***)(u64, u32)>(tx))[3](tx, 1); return *added ? 0 : 1; }
        fn<void (*)(u64, u32*, u64*)>(0x00DAABA0)(query, &id, &tx); return id != none;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
}  // namespace
static const char* book(Ent ped, const u32* ids, int n, const u64* wardrobe, int* added, int* noRoom, int* looked, bool* fatal) {
    *added = *noRoom = *looked = 0; *fatal = true;
    if (g_clothesFault) return "This is off until restart"; if (!sigsOk()) return "Not available on this build";
    const u64 inv = inventoryOf(&ped), query = rd<u64>(inv + 0x198); *fatal = false; if (!inv || !query) return "No character right now";
    const int r = ready(inv); if (r == 0) return "The inventory isn't ready yet";
    if (r > 0) { const int b = bookPieces(query, ids, n, wardrobe, added, noRoom, looked); if (b > 0) return nullptr; if (b == 0) return "The game refused them"; }
    *fatal = true; g_clothesFault = true; logf("inventory: fault, switched off until restart"); return "That faulted and is off until restart";
}
const char* addPieces(Ent ped, const u32* ids, int n, const u64 wardrobe[2], int* added, int* noRoom, int* looked, bool* fatal) { return book(ped, ids, n, wardrobe, added, noRoom, looked, fatal); }
const char* addItems(Ent ped, const u32* ids, int n, int* added, int* noRoom, bool* fatal) { int looked = 0; return book(ped, ids, n, nullptr, added, noRoom, &looked, fatal); }

// ------------------------------------------------------------------ parts of a weapon (inventory items inside an item)
// addRequest is Maxello1's add request, as Kerosene carries it (MIT): the game builds and submits its own transaction.
namespace {
const Sig kPartSigs[] = {
    {0x00B44D50, {0x56,0x57,0x53,0x48,0x83,0xEC,0x20,0x48,0x8D,0xB1,0x00,0x78}}, {0x05A76220, {0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xEC}},   // find, construct
    {0x03EA46A0, {0x56,0x57,0x53,0x48,0x83,0xEC,0x50,0x8B,0x01,0x48,0x8D,0x5C}}, {0x03EA4B70, {0x48,0x83,0xEC,0x28,0x89,0xCA,0xB1,0x01,0xE8,0xA3,0x13,0x01}},   // fill, validate
    {0x055DB994, {0x45,0x33,0xC0,0x33,0xC9,0x41,0x8D,0x50,0x02,0xE9,0x52,0x1B}}, {0x0583D700, {0xE9,0xAB,0x3A,0x2D,0xFC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC}},   // thread, submit
    {0x01B111B0, {0x41,0x56,0x56,0x57,0x53,0x48,0x81,0xEC,0x18,0x02,0x00,0x00}}, {0x00004B40, {0x41,0x57,0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x83,0xEC,0x28}},   // submit's body, lock
    {0x00081790, {0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x53,0x48,0x83,0xEC}}, {0x04D9DAB0, {0x48,0x8B,0x01,0xFF,0x49,0x10,0x75,0x2A,0x49,0xB8,0x00,0x00}}};                                                                             // item definition, unlock
bool g_partFault = false;
struct AddRequest { u32 reason = 0xE4DF46D5, reserved[6]{}, item = 0; int quantity = 1; u32 parent[4]{}, slot = 0, flags = 0, options = 0; u64 more = 0; };
static_assert(offsetof(AddRequest, quantity) == 0x20 && offsetof(AddRequest, parent) == 0x24 && offsetof(AddRequest, slot) == 0x34 && offsetof(AddRequest, more) == 0x40);
int submitAdd(int invId, u32 item, const u64* owner, u32 slot) { // 1 queued, 0 refused, -1 fault
    __try {
        void* const lock = reinterpret_cast<void*>(base + 0x0AAD44E0); fn<void (*)(void*)>(0x00004B40)(lock); int r = 0;
        __try {
            void* const manager = *reinterpret_cast<void**>(base + 0x0A922BD8); void* const inv = manager ? fn<void* (*)(void*, int)>(0x00B44D50)(manager, invId) : nullptr;
            AddRequest q; memcpy(q.parent, owner, 16); q.item = item; q.slot = slot;
            if (inv && fn<bool (*)(u32)>(0x03EA4B70)(q.reason)) {
                alignas(16) u8 request[0x200]{}; fn<void (*)(void*)>(0x05A76220)(request); fn<void (*)(const AddRequest*, void*)>(0x03EA46A0)(&q, request); fn<void (*)()>(0x055DB994)();
                const u32 none = *reinterpret_cast<u32*>(base + 0x0AB3CD80); u32 id = none; fn<void (*)(void*, u32*, const void*, bool)>(0x0583D700)(inv, &id, request, false); fn<void (*)(void*)>(0x00BFE920)(request); r = id != none;
            }
        } __finally { fn<void (*)(void*)>(0x04D9DAB0)(lock); }
        return r;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
int search(u64 query, u32 item, u32 slot, Offer* out, int max, const u64* want, u8* copy) {   // want: only that owner's, copied whole; -1 fault
    __try {
        SlotList l; l.capacity = 4; l.count = 0; l.data = l.own; int n = 0; const bool found = fn<u8 (*)(u64, u32, i64, SlotList*, void*, void*)>(0x008F8C70)(query, item, 1, &l, nullptr, nullptr) != 0;
        for (u32 k = 0; found && l.data && k < l.count && k < 256 && n < max; ++k) {
            const u8* s = l.data + k * 0x38; const u64* o = reinterpret_cast<const u64*>(s); const u32 type = *reinterpret_cast<const u32*>(s + 0x30); if (!type || (slot && type != slot)) continue;
            const u64 id[2]{_rotl64(o[0], 32), _rotl64(o[1], 32)};   // the slot search writes ids with the halves swapped
            if (want && !(id[0] == want[0] && id[1] == want[1]) && !(o[0] == want[0] && o[1] == want[1])) continue;
            out[n].owner[0] = id[0]; out[n].owner[1] = id[1]; out[n].slot = type; out[n].fits = *reinterpret_cast<const i64*>(s + 0x20); if (copy) memcpy(copy, s, 0x38); ++n;
        }
        if (l.data && l.data != l.own) fn<void (*)(void*)>(0x04D9C130)(l.data);
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
int bookOne(u64 query, u32 item, const u8* slot, u32 type) {     // 1 done, 0 refused, -1 fault
    __try {
        const u32 none = *reinterpret_cast<u32*>(base + 0x0AB3CD80); u32 id = none; u64 tx = fn<u64 (*)(u64, u32, u8, u32)>(0x02EC2410)(query, kReason, 0, 0); if (!tx) return 0;
        alignas(16) u8 change[0x200]{}, nothing[16]; memcpy(nothing, reinterpret_cast<void*>(base + 0x0ABB6900), 16);
        fn<void (*)(void*, u32, i64, const u8*, u32, u8, u32, const u8*, u64, u8)>(0x02EBA520)(change, item, 1, slot, type, 0, kReason, nothing, 0, 1);
        fn<void (*)(u64, void*, u8)>(0x015A4F20)(tx, change, 0); fn<void (*)(void*)>(0x00BFE920)(change);
        if (*reinterpret_cast<u32*>(tx + 0x16C)) fn<void (*)(u64, u32*, u64*)>(0x00DAABA0)(query, &id, &tx); else (*reinterpret_cast<void (***)(u64, u32)>(tx))[3](tx, 1);
        return id != none;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
u64 partQuery(Ent ped) {
    if (g_partFault || !sigsOk()) return 0;
    const u64 inv = inventoryOf(&ped), query = inv ? rd<u64>(inv + 0x198) : 0; return query && ready(inv) == 1 ? query : 0;
}
PartAdd partFault() { g_partFault = true; logf("parts: fault, switched off until restart"); return PartAdd::Off; }
}  // namespace
bool checkPartSignatures() {
    static int ok = -1; if (ok >= 0) return ok == 1;
    ok = 1; for (const Sig& s : kPartSigs) { u8 now[12]{}; if (!peek(base + s.rva, now, 12) || memcmp(now, s.b, 12)) { logf("function at %08X differs: weapon parts are limited", s.rva); ok = 0; } } return ok == 1;
}
int partOffers(Ent ped, u32 item, u32 slot, Offer* out, int max) { const u64 q = partQuery(ped); if (!q) return 0; const int n = search(q, item, slot, out, max, nullptr, nullptr); if (n < 0) partFault(); return std::max(n, 0); }
PartAdd addPart(Ent ped, int invId, u32 item, const u64 owner[2], u32 slot) {
    const u64 q = partQuery(ped); if (!q) return PartAdd::Off;
    Offer o; alignas(16) u8 copy[0x38]{}; const int n = search(q, item, slot, &o, 1, owner, copy); if (n < 0) return partFault(); if (!n) return PartAdd::NoSlot;
    if (o.fits > 0) { const int r = bookOne(q, item, copy, o.slot); if (r < 0) return partFault(); if (r) return PartAdd::Ok; }
    if (!checkPartSignatures()) return PartAdd::Refused;         // the slot is full: put it in beside the one that's there
    const int r = submitAdd(invId, item, owner, o.slot); return r < 0 ? partFault() : r ? PartAdd::Ok : PartAdd::Refused;
}
bool giveItemSwap(Ent ped, u32 item) {                           // with no room, the one it replaces goes away instead of falling to the ground
    Args a; const u64 c[9]{ped.a, ped.b, 0, 0, item, 0xFFFFFFFF00000001ull, 0xE4DF46D5ull << 32, 1ull | 2ull << 32, 0}; memcpy(a.v, c, sizeof c); a.n = 9; u64 task = 0;
    return !callWithToken(0xF6B90B9A3B4F8493, a, kVehicleTask, &task);
}
bool giveItemKeep(Ent ped, u32 item) {                           // only where there is room
    Args a; const u64 c[9]{ped.a, ped.b, 0, 0, item, 0xFFFFFFFF00000001ull, 0xE4DF46D5ull << 32, 0, 0}; memcpy(a.v, c, sizeof c); a.n = 9; u64 task = 0;
    return !callWithToken(0xF6B90B9A3B4F8493, a, kVehicleTask, &task);
}
int carryClass(u32 weapon) {                                     // 3 long gun, 2 handgun, 1 melee, -1 unknown
    if (!checkPartSignatures()) return -1;
    u64 def = 0; __try { def = fn<u64 (*)(u32)>(0x00081790)(weapon); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    const u64 a = def ? rd<u64>(def + 0x28) : 0, b = a ? rd<u64>(a + 0x10) : 0; const int k = b ? rd<int>(b + 0x30) : -1; return k >= 0 && k < 16 ? k : -1;
}

// ------------------------------------------------------------------ relationship
float relationship() { return handler(0x90E741FD01D39097) ? call<float>(0x90E741FD01D39097) : -1.f; }
const char* setRelationship(int points) {
    points = std::clamp(points, 0, 100);
    const u64 o = rd<u64>(base + 0x0A94B7A8);
    const int high = rd<int>(o + 0x188), low = rd<int>(o + 0x18C); const u8 blocked = rd<u8>(o + 0x191), zero = 0;
    if (!o || low < 0 || high > 100 || low > high || blocked > 1) return "Not available right now";
    const int h = std::max(high, points), l = std::min(low, points);   // the story limits the range; widen it for this call only
    poke(o + 0x188, &h, 4); poke(o + 0x18C, &l, 4); poke(o + 0x191, &zero, 1);
    call(0xE511D254B392363D, points, 0);
    call(0x3F29BC097139E9E0, points < 21 ? 0 : points < 61 ? 1 : points < 86 ? 2 : 3);
    poke(o + 0x188, &high, 4); poke(o + 0x18C, &low, 4); poke(o + 0x191, &blocked, 1);
    const float now = relationship();
    return now > points - 1.f && now < points + 1.f ? nullptr : "The game didn't keep that value";
}

// ------------------------------------------------------------------ outfits (a model's own looks)
namespace {
struct alignas(16) Key { u8 b[16]{}; u32 id() const { u32 v; memcpy(&v, b, 4); return v; } };
bool g_lookFault = false;
bool lookKey(u64 model, u32 index, Key* k) {
    __try {
        u32 number = 0;
        if (!fn<u64 (*)(u64, u32*, u8)>(0x000BF810)(model, &number, 0)) return false;
        fn<void (*)(u8*, u32, u32)>(0x05B56080)(k->b, number, index);
        return k->id() != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_lookFault = true; return false; }
}
void requestLook(const Key* k) {
    alignas(32) u8 none1[32]{}, none2[32]{}; alignas(16) float pos[4]{}; Key out;
    __try { fn<void (*)(u8*, const u8*, u32, const float*, void*, void*)>(0x007A0E80)(out.b, k->b, 0, pos, none1, none2); } __except (EXCEPTION_EXECUTE_HANDLER) { g_lookFault = true; }
}
bool lookLoaded(const Key* k) { __try { return fn<u8 (*)(const u8*)>(0x019E4DD0)(k->b) != 0; } __except (EXCEPTION_EXECUTE_HANDLER) { g_lookFault = true; return false; } }
bool equipLook(const Ent* ped, const Key* k) {
    alignas(32) u8 none1[32]{}, none2[32]{};
    __try {
        const u64 p = fn<u64 (*)(const Ent*)>(0x0526E340)(ped), rec = fn<u64 (*)(const u8*)>(0x02778940)(k->b);
        if (!p || !rec) return false;
        return fn<u8 (*)(u64, const u8*, u8, u64, void*, void*)>(0x019E4E60)(p, k->b, 2, *reinterpret_cast<u64*>(rec + 0x3D8), none1, none2) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_lookFault = true; return false; }
}
Task wearTask(Ent ped, Key k, std::function<void(const char*)> done) {
    const double until = nowSec() + 12; double ask = 0;
    while (nowSec() < until && !g_lookFault) {
        if (lookLoaded(&k)) { if (equipLook(&ped, &k)) { done(nullptr); co_return; } }
        else if (nowSec() >= ask) { requestLook(&k); ask = nowSec() + 1; }
        co_await wait{0.2};
    }
    done(g_lookFault ? "Outfits faulted and are off until restart" : "The outfit didn't load");
}
u64 modelOf(Ent e) { return call<u64>(0x6DEF2C9A2589560C, e); }
}  // namespace
int lookCount(Ent ped) {
    static u64 model = 0; static int n = 0;
    const u64 m = modelOf(ped);
    if (!m || g_lookFault) return 0;
    if (m != model) { Key k; for (n = 0; n < 128 && lookKey(m, u32(n), &k); ++n) {} model = m; }
    return n;
}
void wearLook(Ent ped, int index, std::function<void(const char*)> done) {
    Key k;
    if (g_lookFault || !lookKey(modelOf(ped), u32(index), &k)) return done("This character has no such outfit");
    start(wearTask(ped, k, std::move(done)));
}

// ------------------------------------------------------------------ story flow (mission skip)
namespace {
constexpr u64 kHeader = 0x00FFFFFFFFFFFFFFull;
constexpr u32 kStory = 0x17CA1D94, kShared = 0x08D17348, kModes = 0x0E8E47D1, kCollections = 0xB6CB0CEB;
std::mutex g_storyLock; std::vector<u32> g_nodes; std::atomic<const char*> g_status{"Idle"};
bool g_storyOff = false, g_storyBusy = false; double g_cooldown = 0;

u64 importOf(u64 prog, u32 name) {
    if (rd<u32>(prog + 0x10) == name) return prog;
    const u32 n = rd<u32>(prog + 0x144); const u64 t = rd<u64>(prog + 0x148);
    for (u32 i = 0; i < n && n <= 512; ++i) if (rd<u32>(t + 24ull * i + 8) == name) { const u64 p = rd<u64>(t + 24ull * i); return rd<u32>(p + 0x10) == name ? p : 0; }
    return 0;
}
u64 typeRec(u64 prog, u32 i) { const u64 t = rd<u64>(prog + 0x30), r = t + 0x88ull * i; return t && rd<u32>(r + 0x1C) == i && rd<u64>(r + 0x50) == prog ? r : 0; }
bool is(u64 obj, u64 type) { return obj && type && (rd<u64>(obj) & kHeader) == type; }

struct Story {
    u64 story = 0, shared = 0, coll = 0, tController = 0, tRunner = 0, tApi = 0, tStore = 0, tContext = 0, tBinder = 0, tExecutor = 0, tDescriptor = 0, tDeferred = 0, tBehaviour = 0;
    u64 controller = 0, runner = 0, context = 0; int controllers = 0; std::vector<u64> binders;
    bool validController(u64 o) const {
        return is(o, tController) && is(rd<u64>(o + 8), tApi) && is(rd<u64>(o + 16), tRunner) && is(rd<u64>(o + 32), tStore) && is(rd<u64>(rd<u64>(o + 16) + 8), tContext);
    }
};
bool vmMatches() {
    static const u8 head[21] = {0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x83,0xEC,0x30,0x48,0x8B,0x41,0x08,0x48,0x89,0xCE};
    static const u8 alloc[14] = {0x56,0x57,0x53,0x48,0x83,0xEC,0x30,0x48,0x8D,0x5C,0x24,0x28,0x48,0x89};
    u8 a[21]{}, b[14]{}; peek(base + 0x03DE1F10, a, 21); peek(base + 0x007CD470, b, 14);
    return !memcmp(a, head, 21) && !memcmp(b, alloc, 14);
}
void scanBlock(const u64* p, size_t n, Story* s, u64* found, int* count, u64* binders, int* nb) {
    for (size_t i = 0; i < n; ++i) {
        const u64 t = p[i] & kHeader; if (t != s->tController && t != s->tBinder) continue;
        if (t == s->tController) { if (*count < 16) found[(*count)++] = i; }
        else if (*nb < 64) binders[(*nb)++] = i;
    }
}
// Walks the script heaps for the story controller. Copies in blocks so a page vanishing mid-scan can't fault the game.
void scanHeaps(Story& s) {
    std::vector<u64> buf(1 << 17); size_t budget = size_t(1) << 30;
    u64 done = 0;
    for (u32 rva : {0x0ABCE1E8u, 0x0ABCE178u}) {
        const u64 start = rd<u64>(base + rva); MEMORY_BASIC_INFORMATION r;
        if (!start || !VirtualQuery(reinterpret_cast<void*>(start), &r, sizeof r) || reinterpret_cast<u64>(r.AllocationBase) == done) continue;
        const u64 heap = done = reinterpret_cast<u64>(r.AllocationBase);
        for (u64 at = heap; budget && VirtualQuery(reinterpret_cast<void*>(at), &r, sizeof r) && reinterpret_cast<u64>(r.AllocationBase) == heap;) {
            const u64 end = reinterpret_cast<u64>(r.BaseAddress) + r.RegionSize;
            if (r.State == MEM_COMMIT && !(r.Protect & PAGE_GUARD) && (r.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)))
                for (; at < end && budget;) {
                    const size_t n = std::min({size_t(end - at), budget, buf.size() * 8});
                    if (peek(at, buf.data(), n)) {
                        u64 c[16], b[64]; int nc = 0, nb = 0;
                        scanBlock(buf.data(), n / 8, &s, c, &nc, b, &nb);
                        for (int i = 0; i < nc; ++i) {
                            const u64 o = at + c[i] * 8;
                            if (s.validController(o) && rd<u8>(rd<u64>(o + 16) + 0x20)) { if (o != s.controller) ++s.controllers; s.controller = o; }
                        }
                        for (int i = 0; i < nb; ++i) s.binders.push_back(at + b[i] * 8);
                    }
                    at += n; budget -= n;
                }
            at = end;
        }
    }
    if (s.controller) { s.runner = rd<u64>(s.controller + 16); s.context = rd<u64>(s.runner + 8); }
}
struct Dict { u64 entries = 0; u32 count = 0, stride = 0, key = 0, val = 0; };
bool openDict(u64 d, Dict* o) {
    if (rd<u32>((rd<u64>(d) & kHeader) + 0x34) != 0x8000004A) return false;
    o->entries = rd<u64>(d + 0x10); o->count = rd<u32>(d + 0x18); o->key = rd<u8>(d + 0x29); o->val = rd<u16>(d + 0x2C); o->stride = rd<u32>(o->entries + 0x10);
    return o->count <= 100000 && o->key >= 8 && o->key + 4 <= o->stride && o->stride <= 128;
}
std::vector<u32> nodesIn(u64 d) {
    std::vector<u32> v; Dict x; if (!openDict(d, &x)) return v;
    for (u32 i = 0; i < x.count; ++i) { const u64 e = x.entries + 0x28 + u64(x.stride) * i; if (rd<int>(e) >= 0) if (const u32 n = rd<u32>(e + x.key)) v.push_back(n); }
    return v;
}
bool has(const std::vector<u32>& v, u32 n) { return std::find(v.begin(), v.end(), n) != v.end(); }

struct VmFn { u32 offset, pad; u64 program; };
int vmRaw(u64 thread, VmFn* f, u32 n, const u64* args, u64* ret, u32 rets) {     // 1 returned, 0 did not finish, -1 fault
    volatile u8* st = reinterpret_cast<volatile u8*>(thread + 0x10); const u8 before = *st; int r;
    __try { *st = 1; reinterpret_cast<void (*)(u64, VmFn*, u32, const u64*, u64*, u32)>(base + 0x03DE1F10)(thread, f, n, args, ret, rets); r = *st == 2; }
    __except (EXCEPTION_EXECUTE_HANDLER) { r = -1; }
    *st = before; return r;
}
bool vm(u64 prog, u32 offset, std::initializer_list<u64> args, u64* ret = nullptr) {
    if (offset >= rd<u32>(prog + 0xF8)) return false;
    VmFn f{offset, 0, prog}; u64 dummy = 0;
    if (vmRaw(cur.thread, &f, u32(args.size()), args.begin(), ret ? ret : &dummy, ret ? 1 : 0) == 1) return true;
    g_storyOff = true; logf("story: script call %06X did not complete; mission tools are off until restart", offset); return false;
}
bool newObject(u64* out, u64 type) { __try { reinterpret_cast<void (*)(u64*, u64)>(base + 0x007CD470)(out, type); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { g_storyOff = true; return false; } }

void say(const char* s) { g_status = s; logf("story: %s", s); }
bool openStory(Story& s) {
    if (g_storyOff) { say("Mission tools are off until restart"); return false; }
    if (!vmMatches()) { say("Not available on this build"); return false; }
    s.story = importOf(cur.root, kStory); s.shared = importOf(cur.root, kShared);
    if (!s.story || !s.shared || !importOf(cur.root, kModes)) { say("The story isn't running yet"); return false; }
    s.coll = importOf(s.shared, kCollections);
    s.tController = typeRec(s.shared, 17881); s.tRunner = typeRec(s.shared, 15749); s.tApi = typeRec(s.shared, 3830); s.tStore = typeRec(s.story, 3869);
    s.tContext = typeRec(s.shared, 19552); s.tBinder = typeRec(s.shared, 20563); s.tExecutor = typeRec(s.shared, 12027);
    s.tDescriptor = typeRec(s.shared, 15850); s.tDeferred = typeRec(s.shared, 22700); s.tBehaviour = typeRec(s.story, 4883);
    if (s.tBehaviour && rd<u64>(s.tBehaviour + 0x10) != 0xC9B96DA99E566EC4ull) s.tBehaviour = 0;
    if (!s.tController) { say("The story controller type wasn't found"); return false; }
    scanHeaps(s);
    if (s.controllers != 1) { say(s.controllers ? "More than one story controller found" : "The story is paused (mission or cutscene running)"); return false; }
    auto nodes = nodesIn(rd<u64>(s.context + 0x18));
    std::lock_guard l(g_storyLock); g_nodes = std::move(nodes); return true;
}
const char* blocked() {
    if (missionActive()) return "Finish or leave the current mission first";
    if (nowSec() < g_cooldown) return "Wait a few seconds for the story to settle";
    if (call<bool>(0xF5B05E48C919637E)) return "The game is saving, try again";
    const u32 who = u32(call<u64>(0x6BB683FC651CCE47, 0));
    return who == 0x072B3FF4 || who == 0xD058819F ? nullptr : "Switch back to Jason or Lucia first";
}
Task jumpTask(u32 node) {
    g_storyBusy = true; struct Off { ~Off() { g_storyBusy = false; } } off;
    for (int i = 0; i < 300 && !cur.story; ++i) co_await wait{};
    if (!cur.story) { say("The story script isn't running"); co_return; }
    if (const char* b = blocked()) { say(b); co_return; }
    Story s; if (!openStory(s)) co_return;
    if (rd<u8>(s.controller + 56)) { say("Another jump is in progress"); co_return; }
    const u64 setType = typeRec(s.coll, 8699), heap = rd<u64>(cur.tls + 0x1470), gc = heap + 0x3978, young = rd<u64>(base + 0x0ABCE178);
    if (!s.coll || !setType || rd<u64>(setType + 0x10) != 0xCA428A12394DDACCull || rd<int>(setType + 0x6C) < 0 || !heap) { say("The story scripts aren't ready"); co_return; }
    // Build the one-element target set. It only stays valid while the script collector doesn't run, so nothing here yields.
    alignas(16) u64 set[2]{}; u64 cmp = 0, added = 0, running = 0, task = 0;
    if (!newObject(set, setType)) { say("Couldn't build the jump target"); co_return; }
    const u64 gc0 = rd<u64>(gc);
    if (set[0] < young || set[0] - young >= 0x200000 || !is(set[0], setType)) { say("Couldn't build the jump target"); co_return; }
    if (!vm(s.coll, 0x3426C, {}, &cmp) || !cmp || rd<u64>(gc) != gc0) { say("The story was busy, try again"); co_return; }
    struct { int count, used, free, version; u64 comparer; } fields{0, 0, -1, 0, cmp};
    if (!poke(set[0] + 8, &fields, sizeof fields) || !vm(s.coll, 0x1EFC10, {set[0], node}, &added) || !u8(added) || rd<u64>(gc) != gc0) { say("The story was busy, try again"); co_return; }
    if (!vm(s.shared, 0x38B3B8, {s.controller})) { say("The story flow couldn't be stopped"); co_return; }
    const bool stopped = vm(s.shared, 0x38B3ED, {s.controller}, &running) && !u8(running);
    const bool alive = rd<u64>(gc) == gc0 && is(set[0], setType) && rd<u64>(set[0] + 24) == cmp;
    if (g_storyOff) { say("A story call failed: reload your save"); co_return; }
    if (!stopped || !alive || !vm(s.shared, 0x7BC90E, {s.controller, set[0], 30, 0, 1}, &task) || !task) {
        if (!g_storyOff) vm(s.shared, 0x38B381, {s.controller});   // put the story back as it was
        say("The game refused the jump"); co_return;
    }
    say("Jumping..."); const double t0 = nowSec(); bool sawBusy = false;
    while (nowSec() - t0 < 300) {
        co_await wait{};
        if (!cur.story) continue;
        if (!s.validController(s.controller)) { say("The story reloaded during the jump"); co_return; }
        if (rd<u8>(s.controller + 56)) { sawBusy = true; continue; }
        if (!sawBusy && nowSec() - t0 < 0.5) continue;
        running = 0; if (!vm(s.shared, 0x38B3ED, {s.controller}, &running)) co_return;
        if (!u8(running)) { vm(s.shared, 0x38B381, {s.controller}); say("The jump was refused; the story was resumed"); co_return; }
        const u64 ctx = rd<u64>(rd<u64>(s.controller + 16) + 8); auto live = nodesIn(rd<u64>(ctx + 0x18));
        const bool there = has(live, node) || has(nodesIn(rd<u64>(ctx + 0x20)), node);
        { std::lock_guard l(g_storyLock); g_nodes = std::move(live); }
        g_cooldown = nowSec() + 30; say(there ? "Jump complete" : "The story moved, but not to that mission"); co_return;
    }
    say("The jump timed out");
}
Task passTask(u32 node) {
    g_storyBusy = true; struct Off { ~Off() { g_storyBusy = false; } } off;
    for (int i = 0; i < 300 && !cur.story; ++i) co_await wait{};
    if (!cur.story) { say("The story script isn't running"); co_return; }
    if (const char* b = blocked()) { say(b); co_return; }
    Story s; if (!openStory(s)) co_return;
    if (!s.tBinder || !s.tExecutor || !s.tDescriptor || !s.tDeferred || !s.tBehaviour) { say("The story scripts aren't ready"); co_return; }
    if (!has(nodesIn(rd<u64>(s.context + 0x18)), node)) { say("That mission isn't available right now"); co_return; }
    u64 exec = 0; int hits = 0;
    for (u64 b : s.binders) if (is(b, s.tBinder) && rd<u64>(b + 8) == s.runner && is(rd<u64>(b + 16), s.tExecutor)) { exec = rd<u64>(b + 16); ++hits; }
    Dict d; u64 beh = 0;
    if (hits != 1 || !openDict(rd<u64>(exec + 0x28), &d) || d.val < d.key + 4 || d.val + 16 > d.stride) { say("The mission runner wasn't found"); co_return; }
    for (u32 i = 0; i < d.count; ++i) {
        const u64 e = d.entries + 0x28 + u64(d.stride) * i;
        if (rd<int>(e) < 0 || rd<u32>(e + d.key) != node) continue;
        const u64 desc = rd<u64>(e + d.val);
        if (is(desc, s.tDescriptor) && rd<u32>(desc + 8) == node) beh = rd<u64>(e + d.val + 8);
        break;
    }
    bool typed = false; for (u32 t : {1316u, 2293u, 537u, 1430u, 4424u}) typed |= is(rd<u64>(beh + 0x70), typeRec(s.story, t));
    const u64 sink = rd<u64>(beh + 0x10);
    const bool waiting = is(beh, s.tBehaviour) && typed && rd<u32>(beh + 8) == node && !rd<u32>(beh + 0x78) && rd<u8>(beh + 0x7E) == 1 && (rd<u64>(beh + 0x58) | rd<u64>(beh + 0x60)) && is(sink, s.tDeferred) && rd<u64>(sink + 0x10);
    if (!waiting) { say("This one can't be skipped: it isn't waiting for a result"); co_return; }
    if (!vm(s.story, 0x14823C, {beh, 0, 1})) { say("The game refused the skip"); co_return; }
    g_cooldown = nowSec() + 30; say("Mission skipped");
}
Task refreshTask() {
    g_storyBusy = true; struct Off { ~Off() { g_storyBusy = false; } } off;
    for (int i = 0; i < 300 && !cur.story; ++i) co_await wait{};
    if (!cur.story) { say("The story script isn't running"); co_return; }
    if (missionActive()) { say("A mission is running"); co_return; }
    Story s; if (openStory(s)) say("Up to date");
}
}  // namespace
bool missionActive() {
    u8 c[10]{}; const u64 f = base + 0x03E95DE0;                 // cmp [rip+x],cl / je / mov [rip+x],cl / ret
    if (!peek(f, c, 10) || c[0] != 0x38 || c[1] != 0x0D || c[8] != 0x88) return false;
    int rel; memcpy(&rel, c + 2, 4); return rd<u8>(f + 6 + rel) != 0;
}
std::vector<u32> activeNodes() { std::lock_guard l(g_storyLock); return g_nodes; }
const char* storyStatus() { return g_status; }
void refreshStory() { if (!g_storyBusy) start(refreshTask()); }
void jumpToMission(u32 node) { if (g_storyBusy) say("Still working on the last request"); else start(jumpTask(node)); }
void passNode(u32 node) { if (g_storyBusy) say("Still working on the last request"); else start(passTask(node)); }
const Mission* findMission(u32 node) { for (int i = 0; i < kMissionCount; ++i) if (kMissions[i].node == node) return &kMissions[i]; return nullptr; }
}  // namespace sys
