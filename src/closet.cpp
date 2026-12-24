// The clothes a character owns are inventory items: root > character > wardrobe > piece. A piece is added the way a shop books a
// purchase, through the game's own inventory transaction (sys::addPieces), so the game keeps it in the save. Nothing is worn or taken off.
// The pace (25 to a transaction, 0.6 s apart) is Kerosene's, found by trying in the game: 0.25 s apart crashed it.
#include "closet.h"
#include "morph.h"
#include "dress.h"
#include "game.h"
#include "store.h"
#include "systems.h"
#include <algorithm>
#include <map>
#include <set>
#include <memory>
#include <mutex>
#include <sstream>
#include <unordered_set>
using namespace game;

namespace {
constexpr u64 N_ME = 0x6471F11FF69D8A77, N_INV = 0x5C09919CEC2DCB5D, N_GUID = 0xE7A37576779202C1, N_RECORD = 0x3B546F7668FF1710, N_CHILD = 0xD4C7C4BB3265B7A0, N_WHO = 0xE14D40F7F7B2B95D, N_EQUIP = 0x7AD89F2F8CBCEE1D, N_HELD = 0x8213FCAC2369AA2B, N_HOLD = 0x12E2F421D207632D;
constexpr u64 N_COORDS = 0x6C660BB25792A0F9, N_MODEL_OF = 0x6DEF2C9A2589560C, N_REQUEST_MODEL = 0x9DB903CF05D701C5, N_MODEL_LOADED = 0x622A2E49ED7C4747, N_RELEASE_MODEL = 0xD742B065B5269106, N_EXISTS = 0xD1F0E9882BD42914, N_DELETE = 0x42E65B68B32C7387, N_MISSION_ENTITY = 0xF7D1A79123E63D77, N_FREEZE = 0x294E68AB82610485, N_VISIBLE = 0x37B27ED0E86B4B03, N_COLLISION = 0xF6BAC47309907DF6;
constexpr u32 kCharacter = 0x4F31C2D3, kWardrobe = 0x350BCC77, kWardrobeSlot = 0x3DABBFA7, kMan = 0x28B9713F, kWoman = 0xF31883A7, kLucia = 0xD058819F;
constexpr double kPause = 0.6;
struct Piece { u32 id; int who, part; std::wstring group, name; };   // who: 0 both, 1 Jason, 2 Lucia, 9 known but not offered
std::vector<Piece> g_all; std::unordered_map<u32, Piece> g_known;   // the ones offered; every one the game lists. Fixed after init
struct Own { u64 guid[2]{}; bool worn = false; };
struct Closet { int who = 0; Ent ped; u64 guid[2]{}; std::unordered_map<u32, Own> has; };
std::mutex g_lock; std::shared_ptr<const Closet> g_closet; std::wstring g_why;
std::atomic<bool> g_reading{false}, g_adding{false}, g_stop{false}, g_dressing{false}; std::atomic<int> g_done{0}, g_todo{0}; std::atomic<double> g_seen{-10};
std::shared_ptr<const Closet> closetNow() { std::lock_guard l(g_lock); return g_closet; }
Ent me() { return call<Ent>(N_ME); }
int whoIs(Ent ped) { return call<u32>(N_WHO, ped) == kLucia ? 2 : 1; }
std::wstring nameOf(int who) { return who == 2 ? L"Lucia" : L"Jason"; }

struct Rec {                                                     // an inventory record as the natives fill it
    alignas(16) u8 b[128]{}; u32 at(int o) const { u32 v; memcpy(&v, b + o, 4); return v; }
    u32 item() const { return at(0x10); } u32 kids() const { return at(0x38); } bool worn() const { return b[0x28] != 0; } bool parent() const { return at(0x14) | at(0x18) | at(0x1C) | at(0x20); }
};
bool child(int inv, const void* of, u32 i, Rec* r) { *r = {}; return call<bool>(N_CHILD, inv, of, int(i), static_cast<void*>(r->b)); }
struct Reader {                                                  // a full wardrobe takes thousands of calls, so it is read over several frames
    int inv = -1, want = 0; Ent ped; const wchar_t* error = nullptr; size_t w = 0; u32 i = 0;
    struct Found { Rec rec; Closet c; }; std::vector<Found> all;
    bool fail(const wchar_t* e) { error = e; return false; }
    bool open() {
        ped = me(); if (!ped) return fail(L"No character right now"); if (morph::away()) return fail(L"You're somebody else right now");
        inv = call<int>(N_INV, ped); if (inv == -1) return fail(L"Only Jason and Lucia have a wardrobe");
        alignas(16) u64 none[4]{}, g[4]{}; if (!call<bool>(N_GUID, inv, static_cast<void*>(none), kWardrobe, kWardrobeSlot, static_cast<void*>(g))) return fail(L"No wardrobe found right now");
        Rec r; bool got = false; for (int up = 0; up < 8; ++up) { r = {}; got = call<bool>(N_RECORD, inv, static_cast<void*>(g), static_cast<void*>(r.b), 0); if (!got || !r.parent()) break; memcpy(g, r.b + 0x14, 16); }
        if (!got) return fail(L"The wardrobe couldn't be read");
        want = whoIs(ped);
        for (u32 k = 0; k < std::min(r.kids(), 64u); ++k) {
            Rec c, x; if (!child(inv, g, k, &c) || c.item() != kCharacter) continue;
            for (u32 j = 0; j < std::min(c.kids(), 256u); ++j) if (child(inv, c.b, j, &x) && x.item() == kWardrobe) { Found f; f.rec = x; f.c.ped = ped; memcpy(f.c.guid, x.b, 16); all.push_back(std::move(f)); }
        }
        return all.empty() ? fail(L"No wardrobe found right now") : true;
    }
    bool step() {                                                // true when everything has been read
        for (int n = 0; n < 200; ++n) {
            if (w >= all.size()) return true;
            Found& f = all[w]; if (i >= std::min(f.rec.kids(), 16384u)) { ++w; i = 0; continue; }
            Rec r; if (child(inv, f.rec.b, i++, &r)) { if (r.item() == kMan) f.c.who = 1; else if (r.item() == kWoman) f.c.who = 2; else { Own& o = f.c.has[r.item()]; if (!o.worn) { memcpy(o.guid, r.b, 16); o.worn = r.worn(); } } }
        }
        return false;
    }
    std::shared_ptr<const Closet> take() { for (auto& f : all) if (f.c.who == want) return std::make_shared<Closet>(std::move(f.c)); error = L"Couldn't tell whose wardrobe this is"; return nullptr; }
};
void publish(std::shared_ptr<const Closet> c, const wchar_t* why) { std::lock_guard l(g_lock); g_closet = std::move(c); g_why = why ? why : L""; }
Task readTask() {
    Reader r; std::shared_ptr<const Closet> c; if (r.open()) { while (!r.step()) co_await wait{}; if (me() == r.ped) c = r.take(); else r.error = L"The character changed"; }
    publish(c, r.error); g_reading = false;
}
void refresh() { if (!g_adding && !g_reading.exchange(true)) post([] { start(readTask()); }); }

// The luxury watches lying around the map. The game keeps a list of collectables found, too: each of these counts as found there once.
std::vector<u32> luxuryWatches(int who) { std::vector<u32> o; for (auto& p : g_all) if (p.part == 23 && (!p.who || p.who == who)) for (auto* b : {L"B&G ", L"Crowex ", L"Novak Laurent "}) if (!p.name.compare(0, wcslen(b), b)) o.push_back(p.id); return o; }
int countAsFound(const Closet& c) {
    constexpr u64 N_KIND = 0xE5A161098DA2AD0D, N_FOUND = 0xB2C37E9607C2C225, N_FIND = 0x0C793668C159D1A9; int n = 0;
    for (u32 id : luxuryWatches(c.who)) if (c.has.count(id) && call<u32>(N_KIND, id) && call<int>(N_FOUND, id) < 1) { call(N_FIND, id, 1); ++n; } return n;
}
Task addTask(std::vector<u32> ids, bool watches = false) {
    std::shared_ptr<const Closet> c; const char* bad = nullptr; Reader first;
    if (first.open()) { while (!first.step()) co_await wait{}; c = first.take(); }
    if (!c) { publish(nullptr, first.error); if (watches) logf("closet: no watches: %s", narrow(first.error ? first.error : L"").c_str()); else toast(first.error); g_adding = false; co_return; }
    ids.erase(std::remove_if(ids.begin(), ids.end(), [&](u32 id) { return c->has.count(id) != 0; }), ids.end());   // read again just now, so nothing is bought twice
    for (u32 id : ids) if (std::none_of(g_all.begin(), g_all.end(), [&](const Piece& p) { return p.id == id && (!p.who || p.who == c->who); })) { bad = "The character changed"; break; }
    const size_t before = c->has.size(); size_t at = 0; int kept = 0, noRoom = 0, batches = 0, misses = 0; g_todo = int(ids.size()); g_done = 0;
    if (!bad) logf("closet: %zu pieces to add for %s, %zu there now", ids.size(), c->who == 2 ? "Lucia" : "Jason", before);
    if (!bad && ids.size() > 100) toast(L"Adding " + std::to_wstring(ids.size()) + L" pieces, about " + std::to_wstring(int(double(ids.size()) / 25 * (kPause + 0.05)) + 1) + L" seconds. You can keep playing");
    while (!bad && at < ids.size() && !g_stop) {
        if (!(me() == c->ped) || whoIs(c->ped) != c->who) { bad = "Stopped: the character changed"; break; }
        int added = 0, looked = 0, full = 0; bool fatal = false;
        const char* e = sys::addPieces(c->ped, &ids[at], int(ids.size() - at), c->guid, &added, &full, &looked, &fatal);
        if (e) { logf("closet: %zu of %zu: %s", at, ids.size(), e); if (fatal || ++misses >= 3) { bad = e; break; } co_await wait{1.0}; continue; }
        misses = 0; at += size_t(looked); kept += added; noRoom += full; g_done = int(at);
        if (!added) { co_await wait{}; continue; }
        co_await wait{kPause};
        if (++batches == 4) {                                    // is the game keeping them? better to find out now than after a hundred
            Reader r; if (r.open()) { while (!r.step()) co_await wait{}; const auto now = r.take(); if (now && now->who == c->who && now->has.size() <= before) { bad = "The game isn't keeping them, so it was stopped"; break; } }
            co_await wait{kPause};
        }
    }
    co_await wait{1.0};
    Reader r; std::shared_ptr<const Closet> end; if (r.open()) { while (!r.step()) co_await wait{}; end = r.take(); } publish(end, r.error);
    const int grew = end && end->who == c->who ? int(end->has.size()) - int(before) : -1;
    logf("closet: %d asked for, %d without a place, wardrobe %zu -> %d%s%s", kept, noRoom, before, grew < 0 ? -1 : int(end->has.size()), bad ? ", " : "", bad ? bad : "");
    if (watches && end && end->who == c->who) logf("closet: %d watches counted as found", countAsFound(*end));
    if (watches && !bad && grew > 0) toast(std::to_wstring(grew) + (grew == 1 ? L" collectable watch" : L" collectable watches") + L" added to " + nameOf(c->who) + L"'s wardrobe"); else if (watches && !bad && ids.empty()) {}
    else if (bad) toast(widen(bad) + (grew > 0 ? L". " + std::to_wstring(grew) + L" were added" : L""));
    else if (grew > 0) toast((g_stop ? L"Stopped. " : L"") + std::to_wstring(grew) + (grew == 1 ? L" piece" : L" pieces") + L" added to " + nameOf(c->who) + L"'s wardrobe");
    else if (ids.empty()) toast(L"Already owned"); else if (noRoom && !kept) toast(L"The wardrobe has no place for that"); else toast(g_stop ? L"Stopped" : L"The game didn't keep anything");
    g_adding = false;
}
void add(std::vector<u32> ids) { if (g_dressing) return toast(L"Wait until the clothes are changed"); if (g_adding.exchange(true)) return toast(L"Still adding the last ones"); g_stop = false; g_done = 0; g_todo = int(ids.size()); start(addTask(std::move(ids))); }   // script thread

// ------------------------------------------------------------------ putting things on
enum : u8 { Top = 1, Legs = 2, Outer = 4, Vest = 8, Bra = 16, Feet = 32, Socks = 64, Head = 128 };
enum { TShirt = 0, Bras = 6, Pants = 10, Hair = 31, HairColour = 32, Beard = 33, BeardColour = 34, Tattoo = 38, Piercing = 39, Parts = 43 };
struct Part { const char* kinds; u8 at, takes; };                // the game's kinds it goes into; where it sits; what gives way to it (always its own part too)
const Part kPart[Parts] = {
    {"tshirts tanktops", Top, Top}, {"shirts", Top, Top}, {"sweatshirts", Top, Top}, {"hoodies sweatshirts", Top, Top}, {"jackets coats", Outer, Outer}, {"vests gilets", Vest, Vest}, {"bras", Bra, Bra | Top},
    {"swimsuit lingerie", Top | Legs | Bra, Top | Legs | Bra}, {"dress", Top | Legs, Top | Legs}, {"costume cycling", Top | Legs, Top | Legs}, {"pants", Legs, Legs}, {"shorts cycling", Legs, Legs}, {"skirts", Legs, Legs}, {"undies", Legs, Legs}, {"pants cycling", Legs, Legs},
    {"shoes boots", Feet, Feet}, {"socks", Socks, Socks}, {"hats", Head, Head}, {"helmets", Head, Head}, {"masks bandanas", 0, 0}, {"shades goggles", 0, 0}, {"headphones", 0, 0}, {"necklaces neckwear", 0, 0}, {"watches", 0, 0}, {"bracelets", 0, 0}, {"rings", 0, 0}, {"gloves", 0, 0},
    {"backpacks handbags dufflebags bagstraps slings", 0, 0}, {"armortorso armorarm armorleg", 0, 0}, {"", Top | Legs | Outer | Vest, Top | Legs | Outer | Vest}, {"", 0, 0},
    {"hair hairstrands", 0, 0}, {"", 0, 0}, {"", 0, 0}, {"", 0, 0}, {"", 0, 0}, {"", 0, 0}, {"", 0, 0}, {"", 0, 0}, {"piercings", 0, 0}, {"", 0, 0}, {"", 0, 0}, {"", 0, 0}};
std::set<u32> g_clothing, g_covering, g_person, g_beardKinds, g_hairKinds;   // kinds: clothes, accessories and hair; only what covers the body; the body itself; facial hair; hair
std::vector<u32> kindsOf(const char* names) { std::vector<u32> o; std::istringstream in(names); std::string n; while (in >> n) for (const char* pre : {"", "alt", "proxy"}) o.push_back(joaat((pre + n).c_str())); return o; }
const Piece* known(u32 id) { const auto i = g_known.find(id); return i == g_known.end() ? nullptr : &i->second; }
std::wstring design(const Piece& p) { return p.name.substr(0, p.name.find(L" - ")); }
bool givesWay(const Piece& old, const Piece& n) {                // tattoos and piercings add up, except the same one in another style
    if (old.id == n.id || old.part >= Parts || n.part >= Parts) return false;
    if (old.part == n.part) return (n.part != Tattoo && n.part != Piercing) || design(old) == design(n);
    return (kPart[n.part].takes & kPart[old.part].at) != 0;
}
bool swapOnly(const Piece& p) { return p.part == Hair || p.part == HairColour || p.part == BeardColour || (p.part < Parts && kPart[p.part].at & (Top | Legs | Bra)); }

OptB keepLook("keep_clothes", true);
constexpr u32 kShave = 1, kOutfit = 2; constexpr double kLands = 2.5;         // a build can still be landing this long after it was asked for
std::shared_ptr<const std::unordered_set<u32>> g_on; std::atomic<bool> g_looking{false}; std::atomic<double> g_looked{-10};
struct Outfit { std::wstring name; int who = 0; std::vector<dress::On> items; };
struct Pick { u32 id = 0; bool on = true; std::shared_ptr<const Outfit> outfit; }; Pick g_pick;        // the newest one waiting; script thread
std::map<std::pair<u32, int>, std::vector<u32>> g_beards;        // a barber's beard is several pieces: which ones, once known
struct Job { bool done = false, ok = false; std::wstring say; };
using Look = std::vector<dress::On>;
bool wears(const Look& l, u32 item) { return std::any_of(l.begin(), l.end(), [&](auto& x) { return x.item == item; }); }
bool sameLook(const Look& a, const Look& b) { auto k = [](const Look& l) { std::vector<std::pair<u32, u32>> v; for (auto& x : l) v.push_back({x.kind, x.item}); std::sort(v.begin(), v.end()); return v; }; return k(a) == k(b); }
std::vector<u32> beardOn(const Look& l) { std::vector<u32> o; for (auto& x : l) if (x.item && g_beardKinds.count(x.kind)) o.push_back(x.item); std::sort(o.begin(), o.end()); o.erase(std::unique(o.begin(), o.end()), o.end()); return o; }
bool wholeBody(const Look& was, const Look& now) { for (auto& x : was) if (g_person.count(x.kind) && std::none_of(now.begin(), now.end(), [&](auto& y) { return y.kind == x.kind; })) return false; return true; }
void refresh();
void lookAt() {
    const auto c = closetNow(); if (c && (!(me() == c->ped) || whoIs(c->ped) != c->who)) refresh();   // switched character with the page open
    Look l; if (!dress::worn(me(), &l)) return; auto s = std::make_shared<std::unordered_set<u32>>(); for (auto& x : l) if (x.item) s->insert(x.item); std::lock_guard g(g_lock); g_on = std::move(s); }

Task settle(Ent ped, Look from, Job* j) {                        // ok: the look changed and then held still
    Look last = from, now; int still = 0; bool changed = false;
    for (int i = 0; i < 15 && still < 2; ++i) { co_await wait{0.2}; if (!dress::worn(ped, &now)) break; if (!sameLook(from, now)) changed = true; still = changed && sameLook(last, now) ? still + 1 : 0; last = now; }
    j->ok = changed; j->done = true;
}
Task putOn(Ent ped, std::vector<u32> ids, Job* j) {              // straight onto the look, each once the game has loaded it. ok: all went on
    std::vector<dress::Key> keys; bool all = true; for (u32 id : ids) { dress::Key k; if (dress::keyFor(ped, id, &k)) { keys.push_back(k); dress::request(k); } else all = false; }
    double ask = nowSec() + 1; const double until = nowSec() + 6; if (!all) keys.clear();
    while (!keys.empty() && nowSec() < until) {
        for (size_t i = 0; i < keys.size();) if (dress::loaded(keys[i])) { if (!dress::wear(ped, keys[i])) all = false; keys.erase(keys.begin() + i); } else ++i;
        if (nowSec() > ask) { ask = nowSec() + 1; for (auto& k : keys) dress::request(k); }
        co_await wait{0.05};
    }
    j->ok = all && keys.empty(); j->done = true;
}
Task learnBeard(Ent ped, int who, u32 id, Job* j) {              // a hidden double wears the barber's item, and its facial hair is what the item is made of
    struct Double { bool back = false; Ent e; }; auto d = std::make_shared<Double>(); const u64 model = call<u64>(N_MODEL_OF, ped);
    call(N_REQUEST_MODEL, model); for (const double t = nowSec(); !call<bool>(N_MODEL_LOADED, model) && nowSec() - t < 6;) co_await wait{};
    V3 at = call<V3>(N_COORDS, ped, true); at.z -= 25; sys::spawnPed(model, at, 0, [d](Ent e, const char*) { d->back = true; d->e = e; }); while (!d->back) co_await wait{};
    call(N_RELEASE_MODEL, model);
    if (d->e) {
        call(N_MISSION_ENTITY, d->e, true, true); call(N_VISIBLE, d->e, false); call(N_COLLISION, d->e, false, false, false); call(N_FREEZE, d->e, true);
        Look l; std::vector<u32> own, got; co_await wait{0.3}; dress::worn(d->e, &l); own = beardOn(l);
        for (int round = 0; round < 2 && got.empty(); ++round) { // nothing new can mean it already has this one: off with it, and again
            if (round) { if (own.empty()) break; for (u32 x : own) dress::takeOff(d->e, x); co_await wait{0.6}; }
            if (dress::build(d->e, {id})) break; std::vector<u32> last; int still = 0;
            for (const double t = nowSec(); nowSec() - t < 4 && still < 4;) { co_await wait{0.1}; call(N_VISIBLE, d->e, false); if (!dress::worn(d->e, &l)) break; const auto now = beardOn(l); still = !now.empty() && (round || now != own) && now == last ? still + 1 : 0; last = now; }
            if (still >= 4) got = last;
        }
        if (call<bool>(N_EXISTS, d->e)) { alignas(16) Ent ref = d->e; call(N_DELETE, &ref); }
        logf("closet: beard %08X is %zu pieces", id, got.size()); if (!got.empty()) { g_beards[{id, who}] = got; j->ok = true; }
    }
    j->done = true;
}
void equip(int inv, const Own& o, bool on) { alignas(16) u64 g[4]{o.guid[0], o.guid[1]}; call(N_EQUIP, inv, static_cast<void*>(g), on, 0u); }

Task change(Pick pick, Job* j) {
    auto fail = [j](std::wstring s) { j->say = std::move(s); j->done = true; };
    const Piece* p = pick.id == kShave ? nullptr : known(pick.id); if (!p && pick.id != kShave) { fail(L"Unknown piece"); co_return; }
    Reader r; if (!r.open()) { fail(r.error); co_return; } while (!r.step()) co_await wait{}; const auto c = r.take(); if (!c) { fail(r.error); co_return; }
    const Ent ped = c->ped; Look was, now; if (!(me() == ped) || !dress::worn(ped, &was)) { fail(dress::ok() ? L"The clothes couldn't be read" : L"Changing clothes isn't available in this session"); co_return; }
    if (p && p->who && p->who != c->who) { fail(L"That one is for " + nameOf(p->who)); co_return; }
    if (!p) { const auto b = beardOn(was); for (u32 x : b) dress::takeOff(ped, x); Job s; start(settle(ped, was, &s)); while (!s.done) co_await wait{}; j->ok = s.ok; fail(b.empty() ? L"No beard to shave" : s.ok ? L"Clean-shaven" : L"The game keeps the beard on"); co_return; }
    const bool mission = sys::missionActive(), isOn = wears(was, p->id); const u32 body = whoIs(ped) == 2 ? kLucia : 0x072B3FF4;
    if (pick.on == isOn) { fail(isOn ? L"Already on" : L"Not on"); co_return; } if (!pick.on && swapOnly(*p)) { fail(L"Put another one on instead"); co_return; }

    // what the look will be: what's on now, less what gives way
    std::vector<u32> list, gone, carry; bool build = !mission && p->part != Hair && p->part != Beard; u8 before = 0, after = pick.on ? kPart[p->part].at : 0;
    for (auto& x : was) {
        const Piece* o = known(x.item);
        if (!o) { const auto k = kindsOf(kPart[p->part].kinds); if (!x.item || !g_clothing.count(x.kind) || std::find(k.begin(), k.end(), x.kind) != k.end()) continue;
            dress::Key key; if (g_covering.count(x.kind) || !dress::keyFor(ped, x.item, &key)) build = false; else if (std::find(carry.begin(), carry.end(), x.item) == carry.end()) carry.push_back(x.item); continue;   // a build loses what it doesn't know: hair and holsters go back on by hand, a mission's outfit can't
        }
        if (o->part < Parts) before |= kPart[o->part].at; if (std::find(list.begin(), list.end(), x.item) != list.end()) continue;
        if (pick.on ? givesWay(*o, *p) : x.item == p->id) { gone.push_back(x.item); continue; }
        list.push_back(x.item); if (o->part < Parts) after |= kPart[o->part].at;
    }
    if (pick.on && p->part != Beard) list.push_back(p->id);
    std::vector<u32> fill; for (const int part : {int(TShirt), int(Pants)}) {   // trousers over a dress take the dress off: something has to go on top
        const u8 need = part == TShirt ? u8(Top | Bra) : u8(Legs); if (!(before & need) || after & need) continue;
        const Piece* best = nullptr; for (auto& x : g_all) if (x.part == part && x.who == c->who && (!best || (c->has.count(x.id) && !c->has.count(best->id)))) best = &x; if (best) { fill.push_back(best->id); list.push_back(best->id); }
    }
    if (!mission) {                                              // the wardrobe is told too, for the pieces it holds
        const auto mine = c->has.find(p->id);
        if (mine != c->has.end()) { if (pick.on) for (auto& [id, o] : c->has) if (const Piece* q = o.worn ? known(id) : nullptr; q && givesWay(*q, *p)) equip(r.inv, o, false); equip(r.inv, mine->second, pick.on); co_await wait{0.1}; }
    }

    if (p->part == Beard) {
        if (!g_beards.count({p->id, c->who})) { Job s; start(learnBeard(ped, c->who, p->id, &s)); while (!s.done) co_await wait{}; if (!s.ok) { fail(L"The game has no " + p->name + L" for " + nameOf(c->who)); co_return; } if (!(me() == ped)) { fail(L"The character changed"); co_return; } }
        const auto want = g_beards[{p->id, c->who}]; dress::worn(ped, &was); const auto old = beardOn(was); std::vector<u32> add; for (u32 x : want) if (!wears(was, x)) add.push_back(x);
        Job s; start(putOn(ped, add, &s)); while (!s.done) co_await wait{};
        if (s.ok) for (u32 x : old) if (std::find(want.begin(), want.end(), x) == want.end()) dress::takeOff(ped, x);
        j->ok = s.ok; fail(s.ok ? p->name : p->name + L" didn't load. Try again"); co_return;
    }
    if (build) {
        if (call<u32>(N_HELD, body)) call(N_HOLD, body, 0u);     // an outfit the game holds would win over the list
        if (const char* e = dress::build(ped, list)) { fail(widen(e)); co_return; }
        const double t = nowSec(); Job s; start(settle(ped, was, &s)); while (!s.done) co_await wait{}; dress::worn(ped, &now);
        std::vector<u32> lost; auto missing = [&] { lost.clear(); for (u32 id : list) if (!wears(now, id) && (id == p->id || wears(was, id) || std::find(fill.begin(), fill.end(), id) != fill.end())) lost.push_back(id); for (u32 id : carry) if (!wears(now, id)) lost.push_back(id); };
        missing(); while (!lost.empty() && nowSec() - t < kLands) { co_await wait{0.1}; dress::worn(ped, &now); missing(); }
        if (!wholeBody(was, now) && me() == ped) {               // never leave a hole: back to what it was
            std::vector<u32> old; for (auto& x : was) if (known(x.item)) old.push_back(x.item); logf("closet: %08X left the body incomplete, going back", p->id); dress::build(ped, old); co_await wait{kLands}; fail(p->name + L" doesn't fit, so it was put back"); co_return;
        }
        if (!lost.empty() && me() == ped) { Job q; start(putOn(ped, lost, &q)); while (!q.done) co_await wait{}; co_await wait{0.4}; dress::worn(ped, &now); }   // hair the wardrobe doesn't hold, mostly
        for (u32 x : gone) if (wears(now, x)) dress::takeOff(ped, x);
        const bool hadHair = std::any_of(was.begin(), was.end(), [](auto& x) { return g_hairKinds.count(x.kind) != 0; });   // the build brings the hair the wardrobe knows, which may not be the one that was on
        if (hadHair) for (auto& x : now) if (x.item && g_hairKinds.count(x.kind) && !wears(was, x.item) && std::find(list.begin(), list.end(), x.item) == list.end()) dress::takeOff(ped, x.item);
        co_await wait{0.05};
    } else if (pick.on) {
        std::vector<u32> off; for (u32 k : kindsOf(kPart[p->part].kinds)) if (std::any_of(was.begin(), was.end(), [&](auto& x) { return x.kind == k; })) off.push_back(k);
        dress::Key k; if (!dress::keyFor(ped, p->id, &k)) { fail(L"The game has no " + p->name + L" for " + nameOf(c->who)); co_return; }
        dress::request(k); for (const double t = nowSec(); !dress::loaded(k) && nowSec() - t < 6;) co_await wait{0.1}; if (!dress::loaded(k)) { fail(p->name + L" didn't load. Try again"); co_return; }   // nothing comes off before the new one is ready
        dress::clear(ped, off); co_await wait{0.05}; Job s, q; start(putOn(ped, {p->id}, &s)); while (!s.done) co_await wait{}; for (u32 x : gone) dress::takeOff(ped, x); start(putOn(ped, fill, &q)); while (!q.done) co_await wait{}; co_await wait{0.4};
    } else { dress::takeOff(ped, p->id); Job s; start(settle(ped, was, &s)); while (!s.done) co_await wait{}; }
    dress::worn(ped, &now); const bool good = wears(now, p->id) == pick.on; j->ok = !sameLook(was, now);
    logf("closet: %s %08X by %s: %s, %zu -> %zu parts, %zu gave way", pick.on ? "on" : "off", p->id, build ? "build" : "hand", good ? "done" : "NOT done", was.size(), now.size(), gone.size());
    fail(good ? (pick.on ? p->name : p->name + L" is off") : pick.on ? p->name + (mission ? L" didn't go on. Try after the mission" : !build && p->part != Hair ? L" didn't go on over this outfit. Change the clothes first" : L" didn't go on") : L"The game keeps " + p->name + L" on");
}
// ---- whole outfits, saved by name: "who|item:kind,item:kind"
Book g_outfits(L"outfits.txt");
bool partOfOutfit(const dress::On& x) { return x.item && (known(x.item) || g_clothing.count(x.kind) || g_beardKinds.count(x.kind)); }
bool outfitNow(int* who, std::string* data) {
    const Ent ped = me(); Look l; if (!ped || !dress::worn(ped, &l)) return false; *who = whoIs(ped); std::set<u32> seen; std::string s;
    for (auto& x : l) if (partOfOutfit(x) && seen.insert(x.item).second) { char b[24]; snprintf(b, sizeof b, "%s%08X:%08X", s.empty() ? "" : ",", x.item, x.kind); s += b; }
    *data = std::to_string(*who) + "|" + s; return !s.empty();
}
Outfit outfitOf(const Book::Entry& e) {
    Outfit o{e.name, atoi(e.data.c_str())}; const size_t a = e.data.find('|'); std::istringstream in(a == std::string::npos ? "" : e.data.substr(a + 1));
    for (std::string s; std::getline(in, s, ',');) { char* end; const u32 id = u32(strtoul(s.c_str(), &end, 16)); if (id) o.items.push_back({id, *end == ':' ? u32(strtoul(end + 1, nullptr, 16)) : 0}); }
    return o;
}
Task wearOutfit(std::shared_ptr<const Outfit> o, Job* j) {
    auto fail = [j](std::wstring s) { j->say = std::move(s); j->done = true; };
    if (sys::missionActive()) { fail(L"Not during a mission"); co_return; }
    Reader r; if (!r.open()) { fail(r.error); co_return; } while (!r.step()) co_await wait{}; const auto c = r.take(); if (!c) { fail(r.error); co_return; }
    const Ent ped = c->ped; Look was, now; if (!(me() == ped) || !dress::worn(ped, &was)) { fail(dress::ok() ? L"The clothes couldn't be read" : L"Changing clothes isn't available in this session"); co_return; }
    if (o->who != c->who) { fail(L"That outfit is " + nameOf(o->who) + L"'s"); co_return; }
    std::set<u32> want; std::vector<u32> list; for (auto& x : o->items) if (want.insert(x.item).second && known(x.item)) list.push_back(x.item);
    auto extras = [&](const Look& l) { std::vector<u32> v; for (auto& x : l) if (partOfOutfit(x) && !want.count(x.item) && std::find(v.begin(), v.end(), x.item) == v.end()) v.push_back(x.item); return v; };
    auto missing = [&](const Look& l) { std::vector<u32> v; for (u32 id : want) if (!wears(l, id)) v.push_back(id); return v; };
    if (want.empty()) { fail(L"That outfit is empty"); co_return; } if (extras(was).empty() && missing(was).empty()) { fail(L"Already wearing " + o->name); co_return; }
    for (auto& [id, own] : c->has) if (own.worn != (want.count(id) != 0)) equip(r.inv, own, want.count(id) != 0); co_await wait{0.1};
    const u32 body = c->who == 2 ? kLucia : 0x072B3FF4; if (call<u32>(N_HELD, body)) call(N_HOLD, body, 0u);
    if (const char* e = dress::build(ped, list)) { fail(widen(e)); co_return; }
    const double t = nowSec(); Job s; start(settle(ped, was, &s)); while (!s.done) co_await wait{}; dress::worn(ped, &now);
    while (!missing(now).empty() && nowSec() - t < kLands) { co_await wait{0.1}; dress::worn(ped, &now); }
    if (!(me() == ped)) { fail(L"The character changed"); co_return; }
    const bool whole = wholeBody(was, now); std::vector<u32> old; if (!whole) {   // never leave a hole: back to what it was
        logf("closet: an outfit left the body incomplete, going back"); want.clear(); list.clear(); for (auto& x : was) if (partOfOutfit(x)) { want.insert(x.item); if (known(x.item)) list.push_back(x.item); } dress::build(ped, list); co_await wait{kLands}; dress::worn(ped, &now);
    }
    std::vector<u32> hand; for (u32 id : missing(now)) { dress::Key k; if (dress::keyFor(ped, id, &k)) hand.push_back(id); }
    if (!hand.empty()) { Job q; start(putOn(ped, hand, &q)); while (!q.done) co_await wait{}; co_await wait{0.4}; if (!(me() == ped)) { fail(L"The character changed"); co_return; } dress::worn(ped, &now); }   // hair and beards, mostly
    for (u32 x : extras(now)) dress::takeOff(ped, x); co_await wait{0.1};
    dress::worn(ped, &now); const size_t left = missing(now).size(); j->ok = !sameLook(was, now); logf("closet: an outfit of %zu, %zu didn't go on", want.size(), left);
    fail(!whole ? o->name + L" doesn't fit, so it was put back" : left ? o->name + L", but " + std::to_wstring(left) + (left == 1 ? L" piece" : L" pieces") + L" didn't go on" : o->name);
}
Task keepTask(Job* j) {                                          // the game may fill the character in again from its old copy right after: put it back and tell it again
    const Ent ped = me(); const u32 body = whoIs(ped) == 2 ? kLucia : 0x072B3FF4; Look want, now; bool held = false;
    if (dress::worn(ped, &want) && !want.empty()) for (int round = 0; round < 3 && !held; ++round) {
        if (!dress::keep(ped, body)) { logf("closet: the look wasn't taken for the save"); break; }
        std::vector<u32> lost; for (const double t = nowSec(); nowSec() - t < 1.5 && lost.empty();) { co_await wait{0.1}; if (!(me() == ped)) { j->done = true; co_return; } if (dress::worn(ped, &now)) for (auto& x : want) if (x.item && !wears(now, x.item) && std::find(lost.begin(), lost.end(), x.item) == lost.end()) lost.push_back(x.item); }
        held = lost.empty(); if (held) break;
        std::vector<u32> extra; for (auto& x : now) if (x.item && g_clothing.count(x.kind) && !wears(want, x.item)) extra.push_back(x.item);
        Job s; start(putOn(ped, lost, &s)); while (!s.done) co_await wait{}; for (u32 x : extra) dress::takeOff(ped, x); co_await wait{0.4};
    }
    if (held) logf("closet: kept for the save"); j->ok = held; j->done = true;
}
Task runner() {
    bool changed = false; double since = 0;
    for (;;) {
        if (g_pick.id) { const Pick p = std::exchange(g_pick, {}); Job j; start(p.outfit ? wearOutfit(p.outfit, &j) : change(p, &j)); while (!j.done) co_await wait{}; if (!g_pick.id) toast(j.say); changed |= j.ok; since = nowSec(); lookAt(); continue; }
        if (!changed || !keepLook || sys::missionActive()) break;
        if (nowSec() - since < 3) { co_await wait{0.1}; continue; }   // while someone is trying things on, only the last look counts
        changed = false; Job k; start(keepTask(&k)); while (!k.done) co_await wait{}; lookAt();
    }
    g_dressing = false;
}
void choose(u32 id, bool on) { if (morph::away()) return toast(L"Not while you're somebody else"); if (g_adding) return toast(L"Wait until the clothes have been added"); g_pick = {id, on, nullptr}; if (!g_dressing.exchange(true)) start(runner()); }
void chooseOutfit(const Book::Entry& e) { if (morph::away()) return toast(L"Not while you're somebody else"); if (g_adding) return toast(L"Wait until the clothes have been added"); g_pick = {kOutfit, true, std::make_shared<const Outfit>(outfitOf(e))}; if (!g_dressing.exchange(true)) start(runner()); }
void saveOutfit(const std::wstring& name, bool over) {
    int who; std::string data; if (g_dressing) return toast(L"Wait until the clothes are changed"); if (!outfitNow(&who, &data)) return toast(L"The clothes couldn't be read");
    const std::wstring got = over ? (g_outfits.replace(name, data) ? name : L"") : g_outfits.add(name, nameOf(who) + L"'s outfit", data); toast(got.empty() ? L"The outfit couldn't be saved" : got + L" saved");
}

bool holds(const Piece& p) { return p.part < Hair || p.part > BeardColour; }   // the wardrobe has no place for hair, beards and their colours
std::vector<const Piece*> piecesOf(const Closet& c, const std::wstring& group, bool all = false) { std::vector<const Piece*> o; for (auto& p : g_all) if ((!p.who || p.who == c.who) && (all || holds(p)) && (group.empty() || p.group == group)) o.push_back(&p); return o; }
Item addAll(const std::wstring& label, const Closet& c, const std::wstring& group) {
    std::vector<u32> ids; for (auto* p : piecesOf(c, group)) if (!c.has.count(p->id)) ids.push_back(p->id);
    if (ids.empty()) return info(L"Nothing left to add", L"");
    const size_t n = ids.size(); Item i = action(label, [ids] { add(ids); }, L"Free, and kept in your save for good. DiVIne can't take them out again, so make a separate save first."); i.confirm = true; i.icon = 0xE710; i.value = [n] { return std::to_wstring(n); }; return i;
}
bool top(Items& o) {                                             // the shared first rows; false when there is nothing to list yet
    const double t = nowSec(); if (t - g_seen > 2) refresh(); g_seen = t;
    if (g_adding) { Item s = action(L"Stop adding", {}, L"What has been added so far stays."); s.local = [] { g_stop = true; }; s.icon = 0xE71A; s.value = [] { return std::to_wstring(int(g_done)) + L" of " + std::to_wstring(int(g_todo)); }; o.push_back(s); return false; }
    if (closetNow()) return true;
    std::wstring why; { std::lock_guard l(g_lock); why = g_why; } o.push_back(info(g_reading || why.empty() ? L"Reading the wardrobe\u2026" : why, L"", L"Load your story and play as Jason or Lucia.")); return false;
}
void watch() { const double t = nowSec(); if (!g_dressing && t - g_looked > 1 && !g_looking.exchange(true)) { g_looked = t; post([] { lookAt(); g_looking = false; }); } }
Items groupPage(const std::wstring& g) {
    Items o; if (!top(o)) return o; watch(); const auto c = closetNow(); if (!c) return o;
    o.push_back(addAll(L"Add all of these", *c, g));
    for (auto* p : piecesOf(*c, g)) { if (c->has.count(p->id)) { o.push_back(info(p->name, L"Owned")); continue; } Item i = action(p->name, [id = p->id] { add({id}); }, L"Adds this one to the wardrobe."); i.icon = 0xE710; o.push_back(i); }
    return o;
}
// ---- the page for putting things on
std::shared_ptr<const std::unordered_set<u32>> onNow() { std::lock_guard l(g_lock); return g_on; }
Item wearItem(const Piece& p, const Closet& c, bool on) {
    Item i = on && swapOnly(p) ? info(p.name, L"On") : on ? action(p.name, [id = p.id] { choose(id, false); }, L"Takes it off.") : action(p.name, [id = p.id] { choose(id, true); }, p.part == Beard ? L"The first time takes a few seconds." : L"");
    i.icon = on ? 0xE73E : 0xE719; if (on) i.value = [] { return std::wstring(L"On"); }; else if (c.has.count(p.id)) i.value = [] { return std::wstring(L"Owned"); }; return i;
}
Items wearGroup(const std::wstring& g) {
    Items o; if (!top(o)) return o; watch(); const auto c = closetNow(); const auto on = onNow(); if (!c) return o; const auto all = piecesOf(*c, g, true);
    if (!all.empty() && all[0]->part == Beard) { Item s = action(L"Clean-shaven", [] { choose(kShave, true); }); s.icon = 0xE711; o.push_back(s); }
    for (auto* p : all) if (on && on->count(p->id)) o.push_back(wearItem(*p, *c, true)); for (auto* p : all) if (!on || !on->count(p->id)) o.push_back(wearItem(*p, *c, false)); return o;
}
Items wearingPage() {
    Items o; if (!top(o)) return o; watch(); const auto c = closetNow(); const auto on = onNow(); if (!c || !on) return o;
    for (auto& p : g_all) if (on->count(p.id)) o.push_back(wearItem(p, *c, true)); if (o.empty()) o.push_back(info(L"Nothing DiVIne knows by name", L"")); return o;
}
}  // namespace

namespace closet {
void tick(double t, Ent ped, bool watches) {
    static Ent last, done; static double since = 0; if (!watches) { done = {}; since = t; return; } if (ped == done) return;
    if (!(ped == last) || morph::away() || sys::missionActive() || call<bool>(0x18AFB44582A4E077, ped) || call<bool>(0x20D007B80AB8D37F)) { last = ped; since = t; return; }
    if (t - since < 3 || g_dressing || g_reading || g_adding.exchange(true)) return;   // the game settles first
    done = ped; g_stop = false; g_done = 0; const auto ids = luxuryWatches(whoIs(ped)); g_todo = int(ids.size()); start(addTask(ids, true));
}
Items outfitPage() {
    return bookPage({&g_outfits, L"Save this outfit\u2026", L"Everything that is on: clothes, hair, beard, makeup and tattoos. Type a name.", L"Puts the whole outfit on. Press F4 to give it a hotkey.", L"Replace with what's on now", L"No saved outfits yet", 0xE771,
        [](std::wstring n) { post([n] { saveOutfit(n, false); }); }, chooseOutfit, [](std::wstring n) { saveOutfit(n, true); }, [](const Book::Entry& e) { return nameOf(atoi(e.data.c_str())); }});
}
void init() {
    g_outfits.load();
    std::istringstream in(resourceText(108)); std::string l;
    while (std::getline(in, l)) {
        if (!l.empty() && l.back() == '\r') l.pop_back(); const size_t a = l.find('|'), b = l.find('|', a + 1), c = l.find('|', b + 1); if (a == std::string::npos || b == std::string::npos || c == std::string::npos) continue;
        const size_t d = l.find('|', c + 1); if (d == std::string::npos) continue;
        const Piece p{u32(strtoul(l.c_str(), nullptr, 16)), atoi(&l[a + 1]), atoi(&l[b + 1]), widen(l.substr(c + 1, d - c - 1)), widen(l.substr(d + 1))}; g_known[p.id] = p; if (p.who != 9) g_all.push_back(p);
    }
    for (int i = 0; i < Parts; ++i) for (u32 k : kindsOf(kPart[i].kinds)) { g_clothing.insert(k); if (kPart[i].at & ~Head || i == 26 || i == 28) g_covering.insert(k); }   // 26 gloves, 28 armour
    for (u32 k : kindsOf("hair")) g_hairKinds.insert(k);
    for (u32 k : kindsOf("hair beard haircaps hairaccessories badges pins patches beltbuckles suspenders aprons holstersshoulder holstersleg holstersarm parachutes lights wings wraps")) g_clothing.insert(k);
    for (const char* k : {"heads", "basetops", "basebottoms", "bodyuppers", "bodylowers", "fullbody", "eyes", "teeth"}) g_person.insert(joaat(k));
    g_beardKinds = {joaat("mustache"), joaat("chin"), joaat("chops"), joaat("stubble")}; for (u32 k : kindsOf("beard")) g_beardKinds.insert(k);
    std::stable_sort(g_all.begin(), g_all.end(), [](const Piece& a, const Piece& b) { return a.name < b.name; }); logf("closet: %zu pieces", g_all.size());
}
Task findSelf(Self* out) {
    static struct { Ent ped; int inv = -1, who = 0; u64 node[2]{}; } known; const Ent ped = me();
    if (!morph::away() && known.who && known.ped == ped && known.inv == call<int>(N_INV, ped) && known.who == whoIs(ped)) { alignas(16) u64 g[4]{known.node[0], known.node[1]}; Rec r; if (call<bool>(N_RECORD, known.inv, static_cast<void*>(g), static_cast<void*>(r.b), 0) && r.item() == kCharacter) { out->inv = known.inv; out->who = known.who; memcpy(out->node, known.node, 16); out->done = true; co_return; } }
    known = {}; Reader r; if (r.open()) { while (!r.step()) co_await wait{}; if (me() == r.ped) { if (const auto c = r.take()) {
        alignas(16) u64 g[4]{c->guid[0], c->guid[1]}; Rec w; if (call<bool>(N_RECORD, r.inv, static_cast<void*>(g), static_cast<void*>(w.b), 0) && w.parent()) { memcpy(known.node, w.b + 0x14, 16); known.ped = r.ped; known.inv = r.inv; known.who = c->who; } else r.error = L"The inventory couldn't be read"; } } else r.error = L"The character changed"; }
    out->error = known.who ? nullptr : r.error ? r.error : L"The inventory couldn't be read"; out->inv = known.inv; out->who = known.who; memcpy(out->node, known.node, 16); out->done = true;
}
Items page() {
    Items o; if (!top(o)) return o; watch(); const auto c = closetNow(); if (!c) return o;
    std::map<std::wstring, std::pair<int, int>> g; int have = 0, all = 0; for (auto* p : piecesOf(*c, L"")) { auto& x = g[p->group]; const int h = int(c->has.count(p->id)); x.first += h; ++x.second; have += h; ++all; }
    o.push_back(info(nameOf(c->who) + L" owns", std::to_wstring(have) + L" of " + std::to_wstring(all), L"For the other one, switch character and open this page again."));
    o.push_back(addAll(L"Add everything", *c, L""));
    std::vector<std::pair<std::wstring, std::pair<int, int>>> v(g.begin(), g.end()); std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second.second > b.second.second; });
    for (auto& [name, n] : v) { Item i = link(name, [name = name] { return groupPage(name); }); i.icon = 0xE719; i.value = [n = n] { return std::to_wstring(n.first) + L" of " + std::to_wstring(n.second); }; o.push_back(i); }
    return o;
}
Items wearPage() {
    Items o; if (!top(o)) return o; watch(); const auto c = closetNow(); const auto on = onNow(); if (!c) return o; size_t n = 0; if (on) for (auto& p : g_all) n += on->count(p.id);
    Item now = link(nameOf(c->who) + L" is wearing", wearingPage, L"Everything that is on. Enter takes a piece off, except tops and bottoms: those can only be swapped."); now.icon = 0xE77B; now.value = [n] { return std::to_wstring(n); }; now.id = L"wearing now"; o.push_back(now);
    { Item k; k.kind = Kind::Toggle; k.label = L"Keep it after loading"; k.on = &keepLook; k.hint = L"Saves what you put on as the outfit the game keeps, a few seconds after your last change. Not during missions."; o.push_back(k); }
    std::map<std::wstring, std::pair<int, int>> g; std::map<std::wstring, std::map<int, int>> parts; for (auto* p : piecesOf(*c, L"", true)) { ++g[p->group].second; ++parts[p->group][p->part]; }
    for (auto& [name, x] : g) { int most = 0; for (auto& [part, n2] : parts[name]) if (n2 > most) { most = n2; x.first = part == 30 || part == 42 ? 99 : part; } }   // in the order of the body, by what most of a kind is
    std::vector<std::pair<std::wstring, std::pair<int, int>>> v(g.begin(), g.end()); std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second.first < b.second.first; });
    for (auto& [name, x] : v) { Item i = link(name, [name = name] { return wearGroup(name); }); i.icon = 0xE719; i.value = [k = x.second] { return std::to_wstring(k); }; o.push_back(i); }
    return o;
}
}  // namespace closet
