#include "modshop.h"
#include "pictures.h"
#include "parts.h"
#include "store.h"
#include <algorithm>
#include <cmath>
#include <cwctype>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <sstream>
#include <shlwapi.h>
using namespace game;

namespace shop {
namespace {
constexpr u32 kRims = 0x5FBD8E4D, kWheels = 0x975AC445, kNeon = 0xE709E2D2, kTint = 0x8FA5BFC6, kBoost = 0xCF237743, kBody = 0x76694229, kTyres = 0xC496B855, kGlass = 0xBF7DCC43;
constexpr u32 kPaint[5] = {0x6111A819, 0x0EE0D415, 0xAF7C31EC, 0x6B7CD98D, 0xFCC27E2B};
constexpr u32 kMaterial[5] = {0xC22B0BD3, 0x1FD596CB, 0xDD9E4400, 0x6791DBB5, 0xFD5446D9};   // paint1_type to paint5_type: how each colour is finished
constexpr u32 kTrackers[] = {0x8BC8BE8D, 0x3A402C7E, 0xBCD8A25F, 0x6CFDDD3E, 0x2147F71C};
constexpr u32 kHidden[] = {parts::kTracker, 0x18824E6B, 0x75939B79, 0x5F826643, 0xEEBEF1A2, 0xBCBDA116};   // dirt, wear, damage scale, tyre removal: not things to shop for

// ---- names and colours, from data/parts.txt and data/modelparts.bin; fixed after init
struct SlotName { u32 slot; std::wstring group, name; };
std::vector<SlotName> g_slotNames; std::unordered_map<u32, size_t> g_slotAt;
std::unordered_map<u32, std::wstring> g_names; std::unordered_map<u32, u32> g_colours; std::vector<u32> g_paints[5];
std::unordered_map<u64, std::vector<u32>> g_models; std::unordered_map<u64, std::wstring> g_titles;

// The game's paint materials, one part per colour layer named "cmn_paint<layer>_type_<key>". The last three have no such name.
enum Shelf { Common, Shift, Worn };
struct Material { const wchar_t* name; const char* key; Shelf shelf = Common; u32 ids[3]{}; };
const Material kMaterials[] = {
    {L"Gloss", "gloss"}, {L"Smooth gloss", "gloss_smooth"}, {L"Satin", "satin_solid"}, {L"Matte", "matte_solid"},
    {L"Metallic", "metallic"}, {L"Premium metallic", "metallic_premium"}, {L"Satin metallic", "satin_metallic"}, {L"Matte metallic", "matte_metallic"},
    {L"Pearlescent", "ior_00"}, {L"Colour shift", "ior_07"},
    {L"Fine glitter", "glitter_small_flake"}, {L"Medium glitter", "glitter_medium_flake"}, {L"Large glitter", "glitter_large_flake"},
    {L"Fine glitter, colour shift", nullptr, Common, {0xC5B6704A, 0x9CB3DDF1, 0x68F821B8}}, {L"Medium glitter, colour shift", nullptr, Common, {0xA108A523, 0xE9DBC3F6, 0xA899989A}}, {L"Large glitter, colour shift", nullptr, Common, {0xCC01BC50, 0x833E9362, 0x15931DDE}},
    {L"Chrome", "metal_chrome"}, {L"Brushed metal", "metal_brushed"}, {L"Matte brushed metal", "metal_brushed_matte"}, {L"Raw", "raw"}, {L"Carbon fibre", "carbon"}, {L"Carbon fibre, large weave", "carbon_l"},
    {L"Colour shift 1", "ior_01", Shift}, {L"Colour shift 2", "ior_02", Shift}, {L"Colour shift 3", "ior_03", Shift}, {L"Colour shift 4", "ior_04", Shift}, {L"Colour shift 5", "ior_05", Shift}, {L"Colour shift 6", "ior_06", Shift}, {L"Colour shift 7", "ior_08", Shift}, {L"Colour shift 8", "ior_09", Shift}, {L"Colour shift 9", "ior_10", Shift},
    {L"Rust, gloss", "bad_rust_gloss", Worn}, {L"Rust, satin", "bad_rust_satin", Worn}, {L"Rust, matte", "bad_rust_matte", Worn}, {L"Spray can, gloss", "bad_spray_gloss", Worn}, {L"Spray can, satin", "bad_spray_satin", Worn}, {L"Spray can, matte", "bad_spray_matte", Worn}, {L"Painted by brush, gloss", "bad_brush_gloss", Worn}, {L"Painted by brush, satin", "bad_brush_satin", Worn}, {L"Painted by brush, matte", "bad_brush_matte", Worn}};
std::unordered_map<u32, const Material*> g_material; std::vector<u32> g_materials[5];   // fixed after init
int layerOf(const u32 (&slots)[5], u32 slot) { for (int k = 0; k < 5; ++k) if (slots[k] == slot) return k; return -1; }
const Material* materialOf(u32 id) { const auto it = g_material.find(id); return it == g_material.end() ? nullptr : it->second; }
bool hidesColour(const Material* m) { return m->key && !strncmp(m->key, "carbon", 6); }

struct Look { float h, s, v; };
Look hsv(u32 c) {
    const float r = (c >> 16 & 255) / 255.f, g = (c >> 8 & 255) / 255.f, b = (c & 255) / 255.f, hi = std::max({r, g, b}), d = hi - std::min({r, g, b});
    float h = !d ? 0 : hi == r ? fmodf((g - b) / d + 6, 6) : hi == g ? (b - r) / d + 2 : (r - g) / d + 4;
    return {h * 60, hi ? d / hi : 0, hi};
}
const wchar_t* const kFamilies[] = {L"Black", L"Grey", L"White", L"Red", L"Orange", L"Brown", L"Yellow", L"Green", L"Blue", L"Purple", L"Pink"};
int family(u32 c) {
    const Look k = hsv(c);
    if (k.v < 0.16f || (k.v < 0.24f && k.s < 0.35f)) return 0;
    if (k.s < 0.14f || (k.s < 0.24f && k.v < 0.5f)) return k.v > 0.82f ? 2 : 1;
    if (k.h < 12 || k.h >= 345) return k.s < 0.55f && k.v > 0.7f ? 10 : 3;
    if (k.h < 45) return k.v < 0.68f || k.s < 0.45f ? 5 : 4;
    if (k.h < 70) return 6; if (k.h < 182) return 7; if (k.h < 255) return 8; if (k.h < 295) return 9; return 10;
}
std::wstring hex(u32 c) { wchar_t b[12]; swprintf_s(b, L"#%06X", c); return b; }
std::wstring colourName(u32 c) {
    const int f = family(c); const float v = hsv(c).v; if (f < 3) return std::wstring(kFamilies[f]) + L" " + hex(c);
    std::wstring n = kFamilies[f]; n[0] = towlower(n[0]); return (v < 0.4f ? L"Dark " + n : v > 0.85f ? L"Bright " + n : std::wstring(kFamilies[f])) + L" " + hex(c);
}

// ---- what the pages show, published whole by the script thread
struct Option { u32 id; std::wstring name; int rgb; bool kit; };  // kit: a mod shop would offer it for this vehicle
struct Slot { u32 slot; std::wstring group, name; std::vector<Option> options; };
using Slots = std::vector<Slot>;
struct View { Ent car; std::wstring title; std::shared_ptr<const Slots> slots; std::map<u32, u32> on; bool broken = false; };
std::mutex g_lock; std::shared_ptr<const View> g_view; std::atomic<double> g_want{-10};
std::shared_ptr<const View> view() { std::lock_guard l(g_lock); return g_view; }
void publish(View v) { auto p = std::make_shared<const View>(std::move(v)); std::lock_guard l(g_lock); g_view = std::move(p); }

// ---- script thread only
Ent g_now; std::unordered_map<u32, u32> g_slotOf; bool g_loading = false; double g_retry = 0, g_refresh = 0, g_reload = 0; u32 g_lastEdit = 0;
std::mt19937 g_rng{std::random_device{}()};
struct Choice { u32 id = 0; std::vector<u32> pieces; };          // a paint or tint is one choice that puts several parts on
struct History { Ent car; std::vector<u32> stock; std::map<u32, Choice> chosen; };
std::deque<History> g_history;

u32 slotOf(u32 id) { const auto it = g_slotOf.find(id); return it == g_slotOf.end() ? 0 : it->second; }
bool has(const std::vector<u32>& v, u32 x) { return std::find(v.begin(), v.end(), x) != v.end(); }
bool hidden(u32 slot) { return std::find(std::begin(kHidden), std::end(kHidden), slot) != std::end(kHidden); }
bool tracker(u32 id) { return slotOf(id) == parts::kTracker || std::find(std::begin(kTrackers), std::end(kTrackers), id) != std::end(kTrackers); }
History* known(Ent car) { for (auto& h : g_history) if (h.car == car) return &h; return nullptr; }
History& history(Ent car) {                                      // the first call for a vehicle remembers how it came
    if (History* h = known(car)) return *h;
    if (g_history.size() >= 16) g_history.pop_front();
    g_history.push_back({car, {}, {}}); parts::api.fitted(car, &g_history.back().stock); return g_history.back();
}
std::wstring nameOf(u32 id, int rgb, size_t nth) {
    if (const auto it = g_names.find(id); it != g_names.end()) return it->second;
    return rgb >= 0 ? colourName(u32(rgb)) : L"Option " + std::to_wstring(nth);
}
// A colour part brings a material of its own along, so the one that was on goes back after a new colour.
struct Keep { Ent car; u32 id = 0; double until = 0; } g_keep[5];
u32 keepMaterial(Ent car, u32 slot, const std::vector<u32>& before) {
    const int k = layerOf(kPaint, slot); if (k < 0) return 0;
    Keep& p = g_keep[k]; u32 id = 0;
    if (p.id && p.car == car && nowSec() < p.until) id = p.id;   // the last colour hasn't had its material back yet
    else for (u32 x : before) if (slotOf(x) == kMaterial[k]) { const Material* m = materialOf(x); id = m && !hidesColour(m) ? x : 0; }
    p = {car, id, nowSec() + 0.5}; return id;
}
void putBack(Ent car, u32 slot, u32 material) {
    const int k = layerOf(kPaint, slot); if (k < 0 || !material || !(g_keep[k].car == car) || g_keep[k].id != material) return;   // another one was picked meanwhile
    std::vector<u32> now; if (parts::api.fitted(car, &now) && !has(now, material)) parts::api.add(car, material);
}
void forgetKeep(u32 slot) { if (const int k = layerOf(kMaterial, slot); k >= 0) g_keep[k].id = 0; }
std::map<u32, u32> whatIsOn(Ent car, const Slots& slots) {
    std::vector<u32> now; parts::api.fitted(car, &now); std::map<u32, u32> on; const History* h = known(car);
    for (u32 id : now) if (const u32 s = slotOf(id)) on[s] = id;
    for (auto& s : slots) if (!on.count(s.slot)) {
        if (h) if (const auto c = h->chosen.find(s.slot); c != h->chosen.end() && c->second.id) { on[s.slot] = c->second.id; continue; }
        if (const u32 id = parts::api.inSlot(car, s.slot)) on[s.slot] = id;
    }
    return on;
}
Task load(Ent car) {
    struct Off { ~Off() { g_loading = false; } } off; g_loading = true;
    if (g_slotOf.empty() && !parts::api.catalogue(&g_slotOf)) { g_retry = nowSec() + 2; if (!parts::checkSignatures()) { View v; v.car = car; v.broken = true; publish(v); } co_return; }
    co_await wait{};
    if (!(g_now == car) || !parts::api.exists(car)) co_return;
    std::vector<u32> order, now, some; const bool listed = parts::api.slots(car, &order); const bool parted = parts::api.fitted(car, &now);
    View v; v.car = car; const u64 model = parts::api.model(car); if (const auto t = g_titles.find(model); t != g_titles.end()) v.title = t->second;
    if (!parted || (!listed && now.empty())) { v.broken = true; publish(std::move(v)); g_retry = nowSec() + 3; co_return; }

    std::map<u32, std::vector<u32>> extra; const auto m = g_models.find(model);   // parts made for this model that no shop lists
    if (m != g_models.end()) for (u32 id : m->second) if (const u32 s = slotOf(id)) extra[s].push_back(id);
    std::set<u32> want(order.begin(), order.end()); for (auto& [s, l] : extra) want.insert(s); for (u32 id : now) if (const u32 s = slotOf(id)) want.insert(s);
    std::vector<u32> universal{kNeon, kTint, kBoost, kTyres}; universal.insert(universal.end(), std::begin(kPaint), std::end(kPaint)); universal.insert(universal.end(), std::begin(kMaterial), std::end(kMaterial)); if (want.count(kWheels)) universal.push_back(kRims);
    want.insert(universal.begin(), universal.end()); co_await wait{};
    for (auto& [id, s] : g_slotOf) if (std::find(universal.begin(), universal.end(), s) != universal.end() && std::find(std::begin(kPaint), std::end(kPaint), s) == std::end(kPaint) && layerOf(kMaterial, s) < 0) extra[s].push_back(id);
    for (int k = 0; k < 5; ++k) { extra[kPaint[k]] = g_paints[k]; std::vector<u32> l; for (u32 id : g_materials[k]) if (slotOf(id) == kMaterial[k]) l.push_back(id); extra[kMaterial[k]] = l; }

    std::vector<u32> sorted; for (auto& n : g_slotNames) if (want.count(n.slot)) sorted.push_back(n.slot);
    for (u32 s : want) if (!g_slotAt.count(s)) sorted.push_back(s);
    auto slots = std::make_shared<Slots>(); int step = 0;
    for (u32 s : sorted) {
        if (!s || hidden(s)) continue;
        if (++step % 8 == 0) { co_await wait{}; if (!(g_now == car) || !parts::api.exists(car)) co_return; }
        Slot o{s}; const auto n = g_slotAt.find(s); wchar_t raw[24]; swprintf_s(raw, L"Part group %08X", s);
        o.group = n == g_slotAt.end() ? L"Other" : g_slotNames[n->second].group; o.name = n == g_slotAt.end() ? raw : g_slotNames[n->second].name;
        std::set<u32> seen; const bool paint = o.group == L"Paint"; const int layer = layerOf(kMaterial, s);
        auto put = [&](u32 id, bool kit) {
            if (!id || !seen.insert(id).second) return;
            int rgb = -1; u32 c; if (const auto k = g_colours.find(id); k != g_colours.end()) rgb = int(k->second); else if (paint && layer < 0 && !g_names.count(id) && parts::api.rgb(id, &c)) rgb = int(c);
            o.options.push_back({id, nameOf(id, rgb, o.options.size() + 1), rgb, kit});
        };
        if (layer >= 0) for (u32 id : extra[s]) put(id, true);   // in the order of the table above
        if (parts::api.options(car, s, &some)) for (u32 id : some) put(id, true);
        const size_t shopped = o.options.size(); if (const auto e = extra.find(s); e != extra.end()) for (u32 id : e->second) put(id, false);
        std::stable_sort(o.options.begin() + shopped, o.options.end(), [](const Option& a, const Option& b) { const bool x = a.name.rfind(L"Option ", 0) == 0, y = b.name.rfind(L"Option ", 0) == 0; return x != y ? y : StrCmpLogicalW(a.name.c_str(), b.name.c_str()) < 0; });
        for (u32 id : now) if (slotOf(id) == s) put(id, false);  // what it came with, so it can always go back on
        if (!o.options.empty()) slots->push_back(std::move(o));
    }
    v.on = whatIsOn(car, *slots); v.slots = std::move(slots); logf("mod shop: %zu groups for this vehicle, %zu parts on it", v.slots->size(), now.size()); publish(std::move(v));
}

// ---- trying parts on: the option under the cursor goes on the vehicle, and comes off again unless Enter keeps it
OptB optTry("shop_preview", true);
struct Wanted { Ent car; u32 slot = 0; Option o{}; double since = 0, seen = -10; bool done = false; } g_wanted; std::mutex g_wantLock;   // the menu thread says what is under the cursor, again and again
struct Trying { bool on = false; Ent car; u32 slot = 0, was = 0, material = 0; Option o{}; std::vector<u32> before, pieces; } g_try;
int g_working = 0;                                               // something is changing parts over several frames
struct Working { Working() { ++g_working; } Working(const Working&) = delete; ~Working() { --g_working; } };
void hover(Ent car, u32 slot, const Option& o) {                 // menu thread
    std::lock_guard l(g_wantLock); const double t = nowSec();
    if (!(g_wanted.car == car) || g_wanted.slot != slot || g_wanted.o.id != o.id || t - g_wanted.seen > 0.5) g_wanted = {car, slot, o, t, t}; else g_wanted.seen = t;
}
void hoverDone(u32 id) { std::lock_guard l(g_wantLock); if (g_wanted.o.id == id) g_wanted.done = true; }
struct Job { bool done = false; };
Task putBefore(Job* job) {                                       // exactly the parts that were on before anything was tried
    const Trying k = g_try; std::vector<u32> now; bool right = false;
    auto rank = [](u32 id) { const u32 sl = slotOf(id); return layerOf(kPaint, sl) >= 0 ? 0 : layerOf(kMaterial, sl) >= 0 ? 2 : 1; };
    for (int round = 0; round < 5 && parts::api.exists(k.car) && !k.before.empty(); ++round) {
        now.clear(); if (!parts::api.fitted(k.car, &now)) break;
        std::vector<u32> off, add; for (u32 id : now) if (!has(k.before, id)) off.push_back(id); for (u32 id : k.before) if (!has(now, id) && !tracker(id)) add.push_back(id);
        if (off.empty() && add.empty()) { right = true; if (round) break; if (k.was && parts::api.inSlot(k.car, k.slot) != k.was) parts::api.add(k.car, k.was); break; }
        std::stable_sort(add.begin(), add.end(), [&](u32 a, u32 b) { return rank(a) < rank(b); });
        for (u32 id : off) parts::api.remove(k.car, id); for (u32 id : add) parts::api.add(k.car, id);
        co_await wait{0.12};
    }
    if (!right && parts::api.exists(k.car)) logf("mod shop: some parts didn't go back after trying %08X", k.o.id);
    g_try = {}; g_refresh = 0; job->done = true;
}
Task untry() { Working w; Job j; start(putBefore(&j)); while (!j.done) co_await wait{}; }
Task tryOn(Ent car, u32 slot, Option o) {
    Working w; Job j; std::vector<u32> now;
    if (g_try.on && (!(g_try.car == car) || g_try.slot != slot)) { start(putBefore(&j)); while (!j.done) co_await wait{}; if (!parts::api.exists(car)) co_return; }
    for (int go = 0; go < 2; ++go) {
        if (!g_try.on) {
            history(car); Trying k; k.on = true; k.car = car; k.slot = slot; if (!parts::api.fitted(car, &k.before) || k.before.empty()) co_return;   // nothing to go back to: don't touch it
            k.was = parts::api.inSlot(car, slot); if (const int l = layerOf(kPaint, slot); l >= 0) for (u32 id : k.before) if (slotOf(id) == kMaterial[l]) { const Material* m = materialOf(id); if (m && !hidesColour(m)) k.material = id; }
            g_try = std::move(k);
        }
        const std::vector<u32> last = std::exchange(g_try.pieces, {}); g_try.o = o;
        if (!parts::api.add(car, o.id)) { j.done = false; start(putBefore(&j)); while (!j.done) co_await wait{}; co_return; }
        co_await wait{0.12}; if (!parts::api.exists(car)) { g_try = {}; co_return; }
        now.clear(); parts::api.fitted(car, &now);
        if (g_try.material && !has(now, g_try.material)) { parts::api.add(car, g_try.material); co_await wait{0.08}; if (!parts::api.exists(car)) { g_try = {}; co_return; } now.clear(); parts::api.fitted(car, &now); }
        for (u32 id : now) if (!has(g_try.before, id)) g_try.pieces.push_back(id);
        const bool stale = std::any_of(last.begin(), last.end(), [&](u32 id) { return id != o.id && has(now, id); });
        if (!stale || go) break;                                 // a piece of the last one stayed behind: start again from how it was
        j.done = false; start(putBefore(&j)); while (!j.done) co_await wait{}; if (!parts::api.exists(car)) co_return;
    }
}
Task afterTrying(std::function<void()> f) {
    while (g_working) co_await wait{};
    if (g_try.on) { Working w; Job j; start(putBefore(&j)); while (!j.done) co_await wait{}; }
    f();
}
void settled(std::function<void()> f) { { std::lock_guard l(g_wantLock); g_wanted.done = true; } if (!g_working && !g_try.on) f(); else start(afterTrying(std::move(f))); }   // everything else that changes parts starts from the real ones
void tryTick(double t) {
    if (g_working || g_loading) return;
    Wanted w; { std::lock_guard l(g_wantLock); w = g_wanted; }
    const bool want = optTry && w.car && w.car == g_now && !w.done && t - w.seen < 0.35 && parts::api.exists(w.car);
    if (!want) { if (g_try.on) start(untry()); return; }
    if (t - w.since < 0.18 || (g_try.on && g_try.car == w.car && g_try.slot == w.slot && g_try.o.id == w.o.id)) return;
    if (!g_try.on) {                                             // the marks may be a moment behind
        const auto v = view(); if (!v || !v->slots || !(v->car == w.car)) return;
        auto on = whatIsOn(w.car, *v->slots); const auto it = on.find(w.slot); const bool already = it != on.end() && it->second == w.o.id;
        if (on != v->on) { View n = *v; n.on = std::move(on); publish(std::move(n)); }
        if (already) return hoverDone(w.o.id);
    }
    start(tryOn(w.car, w.slot, w.o));
}

// ---- changing the vehicle
std::wstring lower(std::wstring s) { if (s.size() > 1 && !iswupper(s[1])) s[0] = towlower(s[0]); return s; }
Task confirmed(Ent car, u32 slot, Option o, std::vector<u32> before, u32 edit, u32 material) {   // the game fits parts over the next frames
    Working w;
    co_await wait{0.15}; if (!parts::api.exists(car)) co_return;
    putBack(car, slot, material); co_await wait{0.25}; if (!parts::api.exists(car)) co_return;
    std::vector<u32> now; parts::api.fitted(car, &now); Choice c{o.id}; for (u32 id : now) if (!has(before, id)) c.pieces.push_back(id);
    const bool took = has(now, o.id) || !c.pieces.empty() || parts::api.inSlot(car, slot) == o.id;
    if (took && !has(now, o.id)) history(car).chosen[slot] = c; else if (took) history(car).chosen.erase(slot);
    g_refresh = 0; g_reload = nowSec() + 0.3; if (edit == g_lastEdit) toast(took ? o.name : L"Nothing changed: it may already be on, or not fit this vehicle");
}
bool same(Ent car) { if (car == g_now && parts::api.exists(car)) return true; toast(L"Get in that vehicle first"); return false; }
void keep() {                                                    // what is being tried stays on
    const Trying k = std::exchange(g_try, {}); Choice c{k.o.id, k.pieces}; std::vector<u32> now; parts::api.fitted(k.car, &now); forgetKeep(k.slot); ++g_lastEdit;
    const bool took = has(now, k.o.id) || !c.pieces.empty() || parts::api.inSlot(k.car, k.slot) == k.o.id; if (took && !has(now, k.o.id)) history(k.car).chosen[k.slot] = c; else if (took) history(k.car).chosen.erase(k.slot);
    logf("mod shop: %08X kept in slot %08X", k.o.id, k.slot); g_refresh = 0; g_reload = nowSec() + 0.3; toast(took ? k.o.name : L"Nothing changed: it may already be on, or not fit this vehicle");
}
Task fitTried(Ent car, u32 slot, Option o);
void fit(Ent car, u32 slot, const Option& o) {
    if (!same(car)) return;
    hoverDone(o.id); if (g_working || g_try.on) { start(fitTried(car, slot, o)); return; }
    history(car); std::vector<u32> before; parts::api.fitted(car, &before);
    const u32 material = keepMaterial(car, slot, before); forgetKeep(slot);
    if (!parts::api.add(car, o.id)) return toast(L"The game wouldn't take that part");
    logf("mod shop: %08X in slot %08X", o.id, slot); start(confirmed(car, slot, o, before, ++g_lastEdit, material));
}
Task fitTried(Ent car, u32 slot, Option o) {                     // Enter while something is on trial
    while (g_working) co_await wait{};
    if (g_try.on && g_try.car == car && g_try.slot == slot && g_try.o.id == o.id) { if (parts::api.exists(car)) keep(); else g_try = {}; co_return; }
    settled([car, slot, o] { fit(car, slot, o); });
}
void takeOff(Ent car, u32 slot, const std::wstring& name) {
    if (!same(car)) return;
    History& h = history(car); std::vector<u32> now, off; parts::api.fitted(car, &now); for (u32 id : now) if (slotOf(id) == slot) off.push_back(id);
    if (const auto c = h.chosen.find(slot); c != h.chosen.end()) { for (u32 id : c->second.pieces) if (has(now, id) && !has(off, id)) off.push_back(id); h.chosen.erase(c); }
    if (off.empty()) if (const u32 id = parts::api.inSlot(car, slot)) off.push_back(id);
    if (off.empty()) return toast(L"There is nothing to take off");
    for (u32 id : off) parts::api.remove(car, id);
    ++g_lastEdit; g_refresh = 0; g_reload = nowSec() + 0.6; toast(name + L" taken off");
}
Task backToStock(Ent car) {
    if (!same(car)) co_return; Working w;
    History* h = known(car); if (!h) { toast(L"Nothing has been changed on it"); co_return; }
    std::vector<u32> now; parts::api.fitted(car, &now); const std::vector<u32> stock = h->stock; h->chosen.clear(); int n = 0; ++g_lastEdit;
    if (stock.empty()) { toast(L"Its original parts couldn't be read"); co_return; }
    for (u32 id : now) if (!has(stock, id)) n += parts::api.remove(car, id);
    co_await wait{0.1}; if (!parts::api.exists(car)) co_return;
    for (u32 id : stock) if (!has(now, id) && !tracker(id)) n += parts::api.add(car, id);
    g_refresh = 0; g_reload = nowSec() + 0.6; toast(n ? L"Back to how it came" : L"It already is as it came");
}
int level(const std::wstring& n) {                               // "Engine Upgrade Stage 3" -> 3, 0 when it isn't a step
    for (const wchar_t* w : {L"Stage ", L"Level "}) if (const size_t at = n.find(w); at != std::wstring::npos) return _wtoi(n.c_str() + at + 6);
    return 0;
}
struct Pick { u32 slot; Option option; };
Task fitAll(Ent car, std::vector<Pick> l, std::wstring done, std::wstring none) {
    if (!same(car)) co_return; Working w;
    if (l.empty()) { toast(none); co_return; }
    history(car); ++g_lastEdit; int n = 0;
    for (auto& p : l) {
        std::vector<u32> before, now; if (!(car == g_now) || !parts::api.exists(car)) co_return;
        parts::api.fitted(car, &before); if (has(before, p.option.id)) { ++n; continue; }
        const u32 material = keepMaterial(car, p.slot, before); forgetKeep(p.slot);
        if (!parts::api.add(car, p.option.id)) continue;
        co_await wait{0.12}; if (!parts::api.exists(car)) co_return;
        putBack(car, p.slot, material);
        parts::api.fitted(car, &now); Choice c{p.option.id}; for (u32 id : now) if (!has(before, id)) c.pieces.push_back(id);
        const bool whole = has(now, p.option.id); n += whole || !c.pieces.empty(); if (whole) history(car).chosen.erase(p.slot); else if (!c.pieces.empty()) history(car).chosen[p.slot] = c;
    }
    g_refresh = 0; g_reload = nowSec() + 0.4; toast(n ? done : none);
}
void upgrade(const View& v) {
    std::vector<Pick> l;
    for (auto& s : *v.slots) if (s.group == L"Performance" && s.slot != kBoost && s.slot != kBody) {
        const Option* best = nullptr; for (auto& o : s.options) if (o.kit && level(o.name) && (!best || level(o.name) > level(best->name))) best = &o;
        if (best) l.push_back({s.slot, *best});
    }
    start(fitAll(v.car, l, L"Fully upgraded", L"There are no upgrades for this vehicle"));
}
void armour(const View& v) {
    start(fitAll(v.car, {{kBody, {0x06F8B9A9, L"", -1, false}}, {kTyres, {0x814A5969, L"", -1, false}}, {kGlass, {0xB8F23806, L"", -1, false}}}, L"Armoured", L"This vehicle can't be armoured"));
}
void surprise(const View& v) {
    static const std::set<u32> body{0x659DA09B, 0xB55E9119, 0xE7A4B1F5, 0x8D48FD33, 0xA0E3AB7F, 0x8CB81681, 0xEF9F3DC2, 0xBC96A7E5, 0x80116E55, 0x805D8F10, 0x1E614435};
    std::vector<Pick> l;
    for (auto& s : *v.slots) {
        std::vector<const Option*> o; const bool any = s.slot == kRims || s.slot == kPaint[0] || s.slot == kPaint[1] || s.slot == kTint;
        if (s.slot == kMaterial[0]) for (auto& x : s.options) if (const Material* m = materialOf(x.id); m && m->shelf == Common && !hidesColour(m)) o.push_back(&x);
        if (any || body.count(s.slot)) for (auto& x : s.options) if (any || x.kit) o.push_back(&x);
        if (!o.empty()) l.push_back({s.slot, *o[g_rng() % o.size()]});
    }
    start(fitAll(v.car, l, L"New look", L"There is nothing to change on this vehicle"));
}

// ---- the garage: "model|plate|part,part,..."
Book g_garage(L"garage.txt");
struct Saved { u64 model = 0; std::string plate; std::vector<u32> parts; };
Saved savedOf(const std::string& d) {
    Saved s; s.model = strtoull(d.c_str(), nullptr, 16); const size_t a = d.find('|'), b = a == std::string::npos ? a : d.find('|', a + 1); if (b == std::string::npos) return s;
    s.plate = d.substr(a + 1, b - a - 1); std::istringstream in(d.substr(b + 1)); for (std::string p; std::getline(in, p, ',');) if (const u32 id = u32(strtoul(p.c_str(), nullptr, 16))) s.parts.push_back(id); return s;
}
std::wstring titleOf(u64 model) { const auto t = g_titles.find(model); return t == g_titles.end() ? L"" : t->second; }
void park(const std::wstring& name, bool over) {
    const Ent car = g_now; if (!car || !parts::api.exists(car)) return toast(L"Get in the vehicle you want to save");
    if (g_slotOf.empty()) parts::api.catalogue(&g_slotOf);
    const u64 model = parts::api.model(car); if (!model) return toast(L"This vehicle couldn't be read"); std::vector<u32> now; const bool read = parts::api.fitted(car, &now) && !now.empty();
    char b[24], plate[9]{}; if (parts::api.plateOf) parts::api.plateOf(car, plate); for (char& ch : plate) if (ch == '|') ch = ' ';
    snprintf(b, sizeof b, "%016llX|", static_cast<unsigned long long>(model)); std::string d = std::string(b) + plate + "|"; bool first = true;
    for (u32 id : now) if (!tracker(id)) { snprintf(b, sizeof b, "%s%08X", first ? "" : ",", id); d += b; first = false; }
    const std::wstring title = titleOf(model), got = over ? (g_garage.replace(name, d) ? name : L"") : g_garage.add(name, title.empty() ? L"Vehicle" : title, d);
    logf("garage: %zu parts saved", now.size()); toast(got.empty() ? L"It couldn't be saved" : read ? got + L" is in your garage" : got + L" saved, but only the model: its parts couldn't be read");
}
Task fitSaved(Ent car, std::wstring name, Saved s) { Working w;  // a new vehicle gets its own parts over its first frames, so this looks again until everything is as saved
    std::vector<u32> now; for (const double t = nowSec(); parts::api.exists(car) && nowSec() - t < 6;) { co_await wait{0.3}; if (parts::api.fitted(car, &now) && !now.empty() && nowSec() - t > 0.6) break; }
    if (g_slotOf.empty()) parts::api.catalogue(&g_slotOf);
    auto rank = [](u32 id) { const u32 sl = slotOf(id); return layerOf(kPaint, sl) >= 0 ? 0 : layerOf(kMaterial, sl) >= 0 ? 2 : 1; };   // a colour brings a material along, so materials go last
    std::stable_sort(s.parts.begin(), s.parts.end(), [&](u32 a, u32 b) { return rank(a) < rank(b); }); std::set<u32> filled; for (u32 id : s.parts) if (slotOf(id)) filled.insert(slotOf(id));
    size_t left = 0; if (!s.parts.empty()) for (int round = 0; round < 6; ++round) {
        if (!parts::api.exists(car)) co_return;
        if (!round) history(car);
        now.clear(); if (!parts::api.fitted(car, &now)) { left = s.parts.size(); break; }
        std::vector<u32> off, add; for (u32 id : s.parts) if (!has(now, id)) add.push_back(id);
        for (u32 id : now) if (!has(s.parts, id) && (tracker(id) || round || !filled.count(slotOf(id)))) off.push_back(id);   // the first time round, what a saved part replaces goes by itself
        left = add.size(); if (add.empty() && off.empty() && round) break;
        for (u32 id : off) parts::api.remove(car, id); for (u32 id : add) parts::api.add(car, id); co_await wait{0.3};
    }
    if (!parts::api.exists(car)) co_return; if (!s.plate.empty()) parts::api.plate(car, s.plate.c_str());
    g_refresh = 0; g_reload = nowSec() + 0.3; logf("garage: %zu parts wanted, %zu didn't go on", s.parts.size(), left); if (left) toast(name + L", but " + std::to_wstring(left) + (left == 1 ? L" part" : L" parts") + L" didn't go on");
}

// ---- pages (UI thread)
using V = std::shared_ptr<const View>;
const Slot* find(const V& v, u32 slot) { if (v && v->slots) for (auto& s : *v->slots) if (s.slot == slot) return &s; return nullptr; }
u32 onIn(const V& v, u32 slot) { const auto it = v->on.find(slot); return it == v->on.end() ? 0 : it->second; }
std::wstring onName(const V& v, const Slot& s) {
    const u32 id = onIn(v, s.slot); if (!id) return L"";
    for (auto& o : s.options) if (o.id == id) return o.name;
    return L"Fitted";
}
Items waitingPage(const V& v) {
    g_want = nowSec();
    if (!v) return {info(L"Get in a vehicle to work on it", L"")};
    if (v->broken) return {info(L"This vehicle can't be modified", L"", L"The game keeps no parts for it, or hasn't loaded them yet.")};
    if (!v->slots) return {info(L"Reading this vehicle\u2019s parts\u2026", L"")};
    return {};
}
Item optionItem(const V& v, const Slot& s, const Option& o) {
    Item i = action(o.name, [car = v->car, slot = s.slot, o] { fit(car, slot, o); }, o.kit ? L"" : L"Not on a mod shop\u2019s list for this vehicle. It may not fit perfectly.");
    if (s.group == L"Paint" || s.slot == kTint || s.slot == kNeon || s.slot == kRims || s.slot == kBoost || s.slot == kTyres) i.hint.clear();
    const bool on = onIn(v, s.slot) == o.id; if (!on && s.group != L"Performance" && s.slot != kBoost) { i.hover = [car = v->car, slot = s.slot, o] { hover(car, slot, o); }; if (optTry && i.hint.empty()) i.hint = L"Press Enter to keep it. Move away and it comes off again."; }
    i.rgb = o.rgb; if (on) { i.value = [] { return std::wstring(L"Fitted"); }; if (o.rgb < 0) i.icon = 0xE73E; } else if (o.rgb < 0) i.icon = layerOf(kMaterial, s.slot) >= 0 ? 0xE790 : 0xE90F;
    return i;
}
Items colours(u32 slot, int fam) {
    const V v = view(); if (Items w = waitingPage(v); !w.empty()) return w;
    Items o; const Slot* s = find(v, slot); if (!s) return o;
    std::vector<const Option*> l; for (auto& x : s->options) if (x.rgb >= 0 && family(u32(x.rgb)) == fam) l.push_back(&x);
    std::stable_sort(l.begin(), l.end(), [](auto a, auto b) { const Look p = hsv(u32(a->rgb)), q = hsv(u32(b->rgb)); return p.v != q.v ? p.v < q.v : p.h < q.h; });
    for (auto x : l) o.push_back(optionItem(v, *s, *x));
    return o;
}
void typed(Ent car, u32 slot, std::wstring t) {
    while (!t.empty() && (t[0] == L'#' || t[0] == L' ')) t.erase(0, 1);
    while (!t.empty() && t.back() == L' ') t.pop_back();
    if (t.size() != 6 || !std::all_of(t.begin(), t.end(), iswxdigit)) return toast(L"Type six digits, like FF6600");
    const u32 c = u32(wcstoul(t.c_str(), nullptr, 16)); const V v = view(); const Slot* s = find(v, slot); const Option* best = nullptr; i64 least = 0;
    if (s) for (auto& o : s->options) if (o.rgb >= 0) {          // weighted for the eye
        const i64 m = ((c >> 16 & 255) + (o.rgb >> 16 & 255)) / 2, r = i64(c >> 16 & 255) - (o.rgb >> 16 & 255), g = i64(c >> 8 & 255) - (o.rgb >> 8 & 255), b = i64(c & 255) - (o.rgb & 255);
        const i64 d = ((512 + m) * r * r >> 8) + 4 * g * g + ((767 - m) * b * b >> 8); if (!best || d < least) best = &o, least = d;
    }
    if (best) post([car, slot, o = *best] { fit(car, slot, o); });
}
Items materials(u32 slot, int shelf) {                            // a shelf of the table, or 3: what only the game lists
    const V v = view(); if (Items w = waitingPage(v); !w.empty()) return w;
    Items o; if (const Slot* s = find(v, slot)) for (auto& x : s->options) { const Material* m = materialOf(x.id); if ((m ? int(m->shelf) : 3) == shelf) o.push_back(optionItem(v, *s, x)); }
    return o;
}
Items slotPage(u32 slot) {
    const V v = view(); if (Items w = waitingPage(v); !w.empty()) return w;
    const Slot* s = find(v, slot); if (!s) return {info(L"This vehicle has nothing here", L"")};
    if (layerOf(kMaterial, slot) >= 0) {
        Items o = materials(slot, Common); const wchar_t* const more[] = {L"More colour shifts", L"Rust and home paint jobs", L"Made for certain vehicles"};
        for (int k = 0; k < 3; ++k) if (const size_t n = materials(slot, k + 1).size()) { Item i = link(more[k], [slot, k] { return materials(slot, k + 1); }); i.icon = 0xE712; i.value = [n] { return std::to_wstring(n); }; o.push_back(i); }
        return o;
    }
    Items o; int coloured = 0; for (auto& x : s->options) coloured += x.rgb >= 0;
    if (coloured > 12) {
        Item t = input(L"Type a colour\u2026", [car = v->car, slot](const std::wstring& x) { typed(car, slot, x); }, L"Six digits, like FF6600. You get the closest paint the game has."); t.icon = 0xE70F; o.push_back(t);
        for (int f = 0; f < int(std::size(kFamilies)); ++f) {
            int n = 0; u32 mid = 0; float sat = -1; for (auto& x : s->options) if (x.rgb >= 0 && family(u32(x.rgb)) == f) { ++n; const Look k = hsv(u32(x.rgb)); if (f < 3 ? n == 1 : k.s * k.v > sat) mid = u32(x.rgb), sat = k.s * k.v; }
            if (n) { Item i = link(kFamilies[f], [slot, f] { return colours(slot, f); }); i.rgb = int(mid); i.value = [n] { return std::to_wstring(n); }; o.push_back(i); }
        }
        for (auto& x : s->options) if (x.rgb < 0) o.push_back(optionItem(v, *s, x));
        return o;
    }
    if (slot != kWheels) { Item off = action(L"Take it off", [car = v->car, slot, n = s->name] { settled([=] { takeOff(car, slot, n); }); }); off.icon = 0xE711; o.push_back(off); }
    for (auto& x : s->options) o.push_back(optionItem(v, *s, x));
    return o;
}
struct Group { const wchar_t* name; wchar_t icon; const wchar_t* hint; };
const Group kGroups[] = {
    {L"Paint", 0xE790, L"A colour and a material for each part of the paint. Main is the body."}, {L"Body", 0xE804, L"Bumpers, hood, spoiler, roof, exhaust and more."}, {L"Wheels and tyres", 0xEA3A, L"Rims, sizes, stance, tyres and brakes."}, {L"Performance", 0xE9F5, L"Engine, brakes, gearbox, suspension, nitrous."},
    {L"Lights", 0xE706, L"Headlights, neon and light tints."}, {L"Windows and interior", 0xE8A7, L"Tint, seats, steering wheel, sound."}, {L"Liveries and stickers", 0xE771, L""}, {L"Sirens and police", 0xEA18, L""}, {L"Plates", 0xE8EC, L""}, {L"Other", 0xE712, L"Parts the game groups without a name."}};
std::string cleanPlate(const std::wstring& t) { std::string o; for (wchar_t c : t) if (o.size() < 8 && ((c < 128 && iswalnum(c)) || (c == L' ' && !o.empty()))) o += char(towupper(c)); while (!o.empty() && o.back() == ' ') o.pop_back(); return o; }
Items groupPage(size_t g) {
    const V v = view(); if (Items w = waitingPage(v); !w.empty()) return w;
    Items o; const std::wstring name = kGroups[g].name;
    if (name == L"Plates") { Item t = input(L"Plate text\u2026", [car = v->car](const std::wstring& x) { const std::string p = cleanPlate(x); if (p.empty()) return toast(L"Letters and numbers only"); post([car, p] { if (!same(car)) return; const char* e = parts::api.plate(car, p.c_str()); toast(e ? widen(e) : L"Plate set to " + widen(p)); }); }, L"Up to 8 letters and numbers."); t.icon = 0xE70F; o.push_back(t); }
    for (auto& s : *v->slots) if (s.group == name) {
        const std::wstring on = onName(v, s); const size_t n = s.options.size(); int rgb = -1; for (auto& x : s.options) if (x.id == onIn(v, s.slot)) rgb = x.rgb;
        Item i = link(s.name, [slot = s.slot] { return slotPage(slot); }); i.value = [on, n] { return on.empty() ? std::to_wstring(n) : on; }; i.icon = kGroups[g].icon; i.rgb = rgb; o.push_back(i);
    }
    return o;
}
}  // namespace

bool partName(u32 part, u32 slot, std::wstring* name, std::wstring* group) {
    const auto n = g_names.find(part); const auto c = n == g_names.end() ? g_colours.find(part) : g_colours.end(); if (n == g_names.end() && c == g_colours.end()) return false;
    const auto s = g_slotAt.find(slot); *group = s == g_slotAt.end() ? L"Vehicle parts" : L"Vehicle: " + g_slotNames[s->second].group;
    *name = (s == g_slotAt.end() ? L"" : g_slotNames[s->second].name + L" - ") + (n != g_names.end() ? n->second : colourName(c->second)); return true;
}
Items page() {
    const V v = view(); if (Items w = waitingPage(v); !w.empty()) return w;
    auto quick = [&](const wchar_t* l, wchar_t icon, void (*f)(const View&), const wchar_t* h) { Item i = action(l, [v, f] { settled([v, f] { if (same(v->car)) f(*v); }); }, h); i.icon = icon; return i; };
    Items o{info(v->title.empty() ? L"Your vehicle" : v->title, std::to_wstring(v->slots->size()) + L" things to change"),
        quick(L"Full upgrade", 0xE74A, upgrade, L"The highest stage of every performance part it takes."), quick(L"Full armour", 0xEA18, armour, L"Bulletproof tyres and glass, and the strongest body."), quick(L"Random look", 0xE8B1, surprise, L"New paint, rims, tint and body parts. Try it a few times.")};
    Item back = quick(L"Back to stock", 0xE7A7, [](const View& x) { start(backToStock(x.car)); }, L"Puts every part back the way the vehicle came."); back.confirm = true; o.push_back(back);
    { Item i; i.kind = Kind::Toggle; i.label = L"Try parts on"; i.on = &optTry; i.icon = 0xE890; i.hint = L"The part, colour or plate you move to goes on the vehicle right away. Enter keeps it; moving away takes it off."; o.push_back(i); }
    for (size_t g = 0; g < std::size(kGroups); ++g) {
        int n = 0; for (auto& s : *v->slots) n += s.group == kGroups[g].name; if (!n && wcscmp(kGroups[g].name, L"Plates")) continue;
        Item i = link(kGroups[g].name, [g] { return groupPage(g); }, kGroups[g].hint); i.icon = kGroups[g].icon; i.value = [n] { return n ? std::to_wstring(n) : std::wstring(); }; o.push_back(i);
    }
    return o;
}
Items garagePage(Spawn spawn) {
    return bookPage({&g_garage, L"Save this vehicle\u2026", L"The one you're in, with every part, its paint and its plate. Type a name.", L"Brings it to you. Press F4 to give it a hotkey.", L"Replace with the one I'm in", L"No saved vehicles yet", 0xE804,
        [](std::wstring n) { post([n] { settled([n] { park(n, false); }); }); }, [spawn](Book::Entry e) { const Saved s = savedOf(e.data); if (!s.model) return toast(L"That one can't be read"); spawn(s.model, e.name, [n = e.name, s](Ent car) { start(fitSaved(car, n, s)); }); },
        [](std::wstring n) { settled([n] { park(n, true); }); }, [](const Book::Entry& e) { return titleOf(savedOf(e.data).model); }, [](const Book::Entry& e) { return pics::nameOf(savedOf(e.data).model); }});
}
Task stripTracker(Ent car, bool say) {
    if (g_slotOf.empty()) parts::api.catalogue(&g_slotOf);
    int found = 0;                                               // a new vehicle gets its parts over the first frames, some of them late
    for (const double pause : {0.0, 0.1, 0.25, 0.5, 1.0, 2.0, 3.0}) {
        if (pause > 0) co_await wait{pause};
        if (!parts::api.exists(car)) co_return;
        std::vector<u32> now; parts::api.fitted(car, &now); std::vector<u32> off; for (u32 id : now) if (tracker(id)) off.push_back(id);
        if (const u32 id = parts::api.inSlot(car, parts::kTracker); id && !has(off, id)) off.push_back(id);
        for (u32 id : off) { parts::api.remove(car, id); ++found; logf("tracker %08X taken off", id); }
        if (History* h = known(car)) h->stock.erase(std::remove_if(h->stock.begin(), h->stock.end(), tracker), h->stock.end());
        if (say) { toast(off.empty() ? L"No tracker on this vehicle" : L"Tracker removed"); say = false; }
    }
    std::vector<u32> now; parts::api.fitted(car, &now); if (std::any_of(now.begin(), now.end(), tracker)) logf("a tracker is still listed after %d tries", found);
}
void tick(double t, Ent car) {
    if (!(car == g_now)) { g_now = car; g_retry = g_reload = 0; std::shared_ptr<const View> none; if (car) { auto v = std::make_shared<View>(); v->car = car; none = v; } std::lock_guard l(g_lock); g_view = none; }
    tryTick(t); if (!car || t - g_want > 1.5) return;
    const V v = view(); if (!v || g_loading || g_try.on || g_working) return;
    if (!v->slots || (g_reload && t > g_reload)) { if (t > g_retry) { g_reload = 0; start(load(car)); } return; }
    if (t > g_refresh) { g_refresh = t + 0.4; auto on = whatIsOn(car, *v->slots); if (on != v->on) { View n = *v; n.on = std::move(on); publish(std::move(n)); } }
}
void init(std::vector<std::pair<u64, std::wstring>> titles) {
    g_garage.load();
    for (auto& [k, n] : titles) g_titles.emplace(k, n);
    std::istringstream in(resourceText(105)); std::string l; g_names.reserve(24000);
    while (std::getline(in, l)) {
        const size_t a = l.find('|'), b = l.find('|', a + 1); if (a == std::string::npos || b == std::string::npos) continue;
        if (l[0] == 'C') { const size_t c = l.find('|', b + 1); const int k = l[2] - '1'; if (c == std::string::npos || k < 0 || k > 4) continue; const u32 id = u32(strtoul(&l[b + 1], nullptr, 16)); g_colours[id] = u32(strtoul(&l[c + 1], nullptr, 16)); g_paints[k].push_back(id); continue; }
        const u32 id = u32(strtoul(&l[a + 1], nullptr, 16));
        if (l[0] == 'P') { std::string n = l.substr(b + 1); if (!n.empty() && n.back() == '\r') n.pop_back(); g_names[id] = widen(n); }
        else if (l[0] == 'S') { const size_t c = l.find('|', b + 1); std::string n = l.substr(c + 1); if (!n.empty() && n.back() == '\r') n.pop_back(); g_slotAt[id] = g_slotNames.size(); g_slotNames.push_back({id, widen(l.substr(b + 1, c - b - 1)), widen(n)}); }
    }
    const std::string m = resourceText(106); size_t at = 0; auto take = [&](void* to, size_t n) { if (at + n > m.size()) return false; memcpy(to, m.data() + at, n); at += n; return true; };
    u32 models = 0, count = 0; std::vector<u32> ids; if (take(&models, 4) && take(&count, 4) && count < 65536) { ids.resize(count); if (!take(ids.data(), count * 4ull)) models = 0; } else models = 0;
    while (models--) {
        u8 len; u16 n; char name[256]{}; if (!take(&len, 1) || !take(&n, 2) || !take(name, len)) break;
        std::vector<u16> ix(n); if (!take(ix.data(), n * 2ull)) break;
        auto& to = g_models[modelKey(name)]; for (u16 i : ix) if (i < ids.size()) to.push_back(ids[i]);
    }
    for (auto& x : kMaterials) for (int k = 0; k < 5; ++k) {
        u32 id = k < 3 ? x.ids[k] : 0; if (x.key) { char n[64]; sprintf_s(n, "cmn_paint%d_type_%s", k + 1, x.key); id = joaat(n); }
        if (id) g_material[id] = &x, g_materials[k].push_back(id), g_names[id] = x.name;
    }
    logf("mod shop: %zu part names, %zu colours, %zu models", g_names.size(), g_colours.size(), g_models.size());
}
}  // namespace shop
