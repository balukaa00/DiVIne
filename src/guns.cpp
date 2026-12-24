// A gun is an item in the character's weapon locker. Its base part sits in the gun's own slot, and every attachment, camo and
// finish hangs under that. A part is booked into its slot with the game's own transaction and then equipped, as a shop does it.
// How the game stores all this, and the catalogue of parts, come from Kerosene (MIT): see licenses\NOTICE.md.
#include "guns.h"
#include "closet.h"
#include "picturekeys.h"
#include "store.h"
#include "systems.h"
#include <algorithm>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <sstream>
#include <unordered_map>
#include "guncatalog.inc"
using namespace game;

namespace guns {
namespace {
constexpr u64 N_ME = 0x6471F11FF69D8A77, N_RECORD = 0x3B546F7668FF1710, N_CHILD = 0xD4C7C4BB3265B7A0, N_EQUIP = 0x7AD89F2F8CBCEE1D, N_HELD_GUN = 0x465FE2ABC5781BB4, N_SELECT = 0xAB6883F352096D4D, N_CARRIED = 0x2BD74AAD0D65E791;
constexpr u64 N_REMOVE_KIND = 0xEA2BB98924C11E6C, N_REMOVE_GUN = 0x6E7EEB7AAE3C48EA, N_AMMO_OF = 0xCD94608B80152C74, N_MOST_AMMO = 0x85DF36CC23E9EDD3, N_SET_AMMO = 0xEE189281A02E1E0F, N_VALID = 0xA30CCB4C6C838EE9, N_DEAD = 0x18AFB44582A4E077;
constexpr u32 kLocker = 0x7A2BBA25, kUnarmed = 0x5595784F, kRemoved = 0x8F86DE4F; constexpr u32 kPlaces[] = {0x7A78C04D, 0xB0D77466, 0x1D2757A5};

// ---- the inventory
struct Rec { alignas(16) u8 b[128]{}; u32 at(int o) const { u32 v; memcpy(&v, b + o, 4); return v; } u32 item() const { return at(0x10); } u32 slot() const { return at(0x24); } u32 kids() const { return at(0x38); } bool on() const { return b[0x28] != 0; } };
struct Id { u64 v[2]{}; bool operator==(const Id&) const = default; };
Id idOf(const Rec& r) { Id i; memcpy(i.v, r.b, 16); return i; }
bool record(int inv, Id id, Rec* r) { alignas(16) u64 g[4]{id.v[0], id.v[1]}; *r = {}; return call<bool>(N_RECORD, inv, static_cast<void*>(g), static_cast<void*>(r->b), 0); }
bool child(int inv, Id of, u32 i, Rec* r) { alignas(16) u64 g[4]{of.v[0], of.v[1]}; *r = {}; return call<bool>(N_CHILD, inv, static_cast<void*>(g), int(i), static_cast<void*>(r->b)); }
void equip(int inv, Id id, bool on, u32 slot) { alignas(16) u64 g[4]{id.v[0], id.v[1]}; call<int>(N_EQUIP, inv, static_cast<void*>(g), on, on ? slot : 0u); }
u32 inHand(Ent p) { alignas(16) u64 o[2]{}; call(N_HELD_GUN, p, static_cast<void*>(o), 0, false); return u32(o[0]); }
bool carried(Ent p, u32 w) { return call<bool>(N_CARRIED, p, w); }
void select(Ent p, u32 w) { call(N_SELECT, p, w, true, 0, false, false, 0); }

const WmWeapon* gunOf(u32 w) { for (auto& g : kWmWeapons) if (g.weapon == w) return &g; return nullptr; }
const WmSlot& slotAt(const WmWeapon& g, int i) { return kWmSlots[g.first + i]; }
struct Owned { u32 weapon; Id id; bool worn; };
std::vector<Owned> ownedGuns(const closet::Self& me) {           // what the locker holds
    std::vector<Owned> o; Rec n, l, r; const Id self{{me.node[0], me.node[1]}}; if (!record(me.inv, self, &n)) return o;
    for (u32 i = 0; i < std::min(n.kids(), 512u); ++i) if (child(me.inv, self, i, &l) && l.item() == kLocker)
        for (u32 k = 0; k < std::min(l.kids(), 512u); ++k) if (child(me.inv, idOf(l), k, &r) && std::find(std::begin(kPlaces), std::end(kPlaces), r.slot()) != std::end(kPlaces)) o.push_back({r.item(), idOf(r), r.on()});
    std::stable_sort(o.begin(), o.end(), [](auto& a, auto& b) { return a.worn > b.worn; }); return o;
}
struct Part { u32 item, slot, root; int depth; bool on; Id id, parent; };
struct Gun { const WmWeapon* g = nullptr; int inv = -1; Id id; std::vector<Part> parts; };
bool readGun(int inv, Id id, u32 weapon, Gun* out) {
    *out = {gunOf(weapon), inv, id, {}}; Rec r; if (!out->g || !record(inv, id, &r) || r.item() != weapon) return false;
    struct Todo { Id id; int depth; u32 root; }; std::vector<Todo> todo{{id, 0, 0}};
    while (!todo.empty() && out->parts.size() < 256) {
        const Todo q = todo.back(); todo.pop_back(); if (!record(inv, q.id, &r)) continue; const u32 n = std::min(r.kids(), 128u);
        for (u32 i = 0; i < n; ++i) { Rec k; if (!child(inv, q.id, i, &k)) continue; const Part p{k.item(), k.slot(), q.depth ? q.root : k.slot(), q.depth, k.on(), idOf(k), q.id}; out->parts.push_back(p); if (q.depth < 2 && k.kids()) todo.push_back({p.id, q.depth + 1, p.root}); }
    }
    return true;
}
bool counts(const Gun& g, const Part& p) { return p.root == g.g->baseSlot; }   // only what hangs from the gun's own slot is seen on it
u32 onIn(const Gun& g, u32 slot) { for (auto& p : g.parts) if (p.slot == slot && p.on && counts(g, p)) return p.item; return 0; }
const Part* baseOf(const Gun& g) {                               // the standard base part, else the one that is on, else any
    const Part *on = nullptr, *any = nullptr; for (auto& p : g.parts) if (!p.depth && p.slot == g.g->baseSlot) { if (p.item == g.g->basePart) return &p; if (p.on && !on) on = &p; if (!any) any = &p; } return on ? on : any;
}

// ---- the catalogue
std::unordered_map<u32, std::wstring> g_names; std::unordered_map<u32, const WmPart*> g_part;
std::wstring nameOf(u32 w) { const auto i = g_names.find(w); return i == g_names.end() ? L"Weapon" : i->second; }
std::wstring half(const WmSlot& s, bool second) { const std::string k = kWmKinds[s.kind]; const size_t b = k.find('|'); return widen(second ? k.substr(b + 1) : k.substr(0, b)); }
std::wstring sentence(std::wstring s) { for (size_t i = 1; i < s.size(); ++i) if (s[i - 1] == L' ' && i + 1 < s.size() && iswlower(s[i + 1])) s[i] = towlower(s[i]); return s; }
struct Way { u32 id; std::wstring name; const WmPart* part; };   // id 0: nothing there
std::vector<Way> waysFor(const WmSlot& s) {
    std::vector<Way> o; const std::wstring aspect = half(s, true);
    if (s.palette >= 0) {
        const WmPalette& p = kWmPalettes[s.palette]; o.push_back({0, L"As it came", nullptr});
        for (int i = 0; i < p.count; ++i) {
            const WmFinish& f = kWmFinishes[p.first + i]; std::wstring n = widen(f.name);
            if (n.empty()) { const auto t = std::lower_bound(std::begin(kWmFinishTones), std::end(kWmFinishTones), f.hash, [](const WmTone& a, u32 h) { return a.hash < h; }); n = (t != std::end(kWmFinishTones) && t->hash == f.hash ? widen(kWmTones[t->tone]) : aspect) + L" " + std::to_wstring(i + 1); }
            o.push_back({f.hash, n, nullptr});
        }
        return o;
    }
    bool standard = false; for (int i = 0; i < s.count; ++i) standard |= kWmParts[s.first + i].flags & 1;
    if (!standard || s.finish) o.push_back({0, s.finish ? L"As it came" : L"None", nullptr});
    for (int i = 0; i < s.count; ++i) { const WmPart& p = kWmParts[s.first + i]; o.push_back({p.hash, *p.name ? widen(p.name) : L"Option " + std::to_wstring(i + 1), &p}); }
    return o;
}
u32 standardFor(const WmSlot& s) { if (s.palette < 0 && !s.finish) for (int i = 0; i < s.count; ++i) if (kWmParts[s.first + i].flags & 1) return kWmParts[s.first + i].hash; return 0; }
u32 effective(const WmSlot& s, u32 on) { return on ? on : standardFor(s); }

// ---- changing a gun
struct Job { bool done = false, ok = false; std::string why; };
struct Want { u32 slot, part; }; using Plan = std::vector<Want>;
bool g_busy = false; double g_next = 0; std::atomic<bool> g_working{false};
struct Busy { Busy() { g_busy = g_working = true; } Busy(const Busy&) = delete; ~Busy() { g_busy = g_working = false; g_next = 0; } };
Ent me() { return call<Ent>(N_ME); }
Task fitOne(closet::Self self, Ent ped, Id id, u32 weapon, u32 part, u32 slot, Job* j) {
    Gun g; if (!readGun(self.inv, id, weapon, &g)) { j->why = "gun"; j->done = true; co_return; }
    const bool own = slot == g.g->baseSlot; const Part* base = baseOf(g); Id owner = own || !base ? id : base->id;
    if (!own) {                                                  // the game says which part of this gun holds that slot; the standard base part is the guess
        sys::Offer o[16]; const int n = sys::partOffers(ped, part, slot, o, 16); i64 best = -1;
        for (int i = 0; i < n; ++i) for (auto& p : g.parts) if (counts(g, p) && p.id == Id{{o[i].owner[0], o[i].owner[1]}} && o[i].fits > best) { best = o[i].fits; owner = p.id; }
    }
    auto find = [&](Rec* r) { Rec top; bool found = false; if (record(self.inv, owner, &top)) for (u32 i = 0; i < std::min(top.kids(), 256u); ++i) { Rec k; if (child(self.inv, owner, i, &k) && k.item() == part && k.slot() == slot) { *r = k; found = true; if (k.on()) break; } } return found; };
    Rec r; bool have = find(&r);
    if (!have) {
        sys::PartAdd a = sys::addPart(ped, self.inv, part, owner.v, slot);
        const Part* standard = nullptr; for (auto& p : g.parts) if (!p.depth && p.slot == g.g->baseSlot && p.item == g.g->basePart) standard = &p;
        if (a == sys::PartAdd::NoSlot && !own && standard && base != standard) {   // a special version of the gun takes no parts: its standard body does
            const Id special = base->id, plain = standard->id; equip(self.inv, plain, true, g.g->baseSlot); equip(self.inv, special, false, 0); co_await wait{0.1}; owner = plain; a = sys::addPart(ped, self.inv, part, owner.v, slot);
        }
        if (a != sys::PartAdd::Ok) { j->why = a == sys::PartAdd::Off ? "off" : a == sys::PartAdd::NoSlot ? "noslot" : "refused"; j->done = true; co_return; }
        for (const double t = nowSec(); nowSec() - t < 2 && !(have = find(&r));) co_await wait{0.05};
        if (!have) { j->why = "refused"; j->done = true; co_return; }
    }
    const Id it = idOf(r); bool on = r.on();
    if (!on) { equip(self.inv, it, true, slot); for (const double t = nowSec(); nowSec() - t < 0.6 && !on;) { co_await wait{0.03}; on = record(self.inv, it, &r) && r.on(); } }
    if (on && readGun(self.inv, id, weapon, &g)) for (auto& p : g.parts) if (p.slot == slot && p.on && !(p.id == it) && counts(g, p)) equip(self.inv, p.id, false, 0);
    j->ok = on; if (!on) j->why = "equip"; j->done = true;
}
Task takeOne(closet::Self self, Id id, u32 weapon, u32 slot, Job* j) {
    Gun g; if (!readGun(self.inv, id, weapon, &g)) { j->why = "gun"; j->done = true; co_return; }
    for (auto& p : g.parts) if (p.slot == slot && p.on && counts(g, p)) equip(self.inv, p.id, false, 0);
    for (const double t = nowSec(); nowSec() - t < 0.6 && !j->ok;) { co_await wait{0.03}; j->ok = readGun(self.inv, id, weapon, &g) && !onIn(g, slot); }
    if (!j->ok) j->why = "equip"; j->done = true;
}
Task giveGun(Ent ped, u32 weapon, Job* j) {                      // into a free place, or in place of another of its kind
    for (int go = 0; go < 2 && !carried(ped, weapon); ++go) { go ? sys::giveItemSwap(ped, weapon) : sys::giveItemKeep(ped, weapon); for (const double t = nowSec(); nowSec() - t < 1 && !carried(ped, weapon);) co_await wait{}; }
    j->ok = carried(ped, weapon); if (!j->ok) j->why = "give";
    if (j->ok) if (const u32 kind = call<u32>(N_AMMO_OF, ped, weapon)) { alignas(16) int most[4]{}; call(N_MOST_AMMO, ped, static_cast<void*>(most), weapon); if (most[0] > 0 && most[0] < 100000) call(N_SET_AMMO, ped, kind, most[0], 0); }
    j->done = true;
}
bool finishTaken(const Gun& g, const Want& w) {                  // the game never puts a second finish into a slot that has one
    if (!w.part) return false; bool finish = false; for (int i = 0; i < g.g->count; ++i) finish |= slotAt(*g.g, i).slot == w.slot && slotAt(*g.g, i).finish; if (!finish) return false;
    bool there = false; for (auto& p : g.parts) if (p.slot == w.slot && counts(g, p)) { if (p.item == w.part) return false; there = true; } return there;
}
Plan planOf(const Gun& g) { Plan o; for (int i = 0; i < g.g->count; ++i) o.push_back({slotAt(*g.g, i).slot, onIn(g, slotAt(*g.g, i).slot)}); return o; }
struct Result { int changed = 0, failed = 0; std::string why; std::wstring also; };
Task build(closet::Self self, Ent ped, u32 weapon, u32 base, Plan plan, bool say, Result* out, Job* j) {   // base: a special version's body, 0 to leave it
    struct End { Job* j; ~End() { j->done = true; } } end{j}; const WmWeapon* cat = gunOf(weapon); if (!cat) co_return;
    auto mine = [&] { std::vector<Id> o; for (auto& x : ownedGuns(self)) if (x.weapon == weapon && o.size() < 4) o.push_back(x.id); return o; };
    std::vector<Id> ids = mine(); if (ids.empty()) { out->why = "gun"; ++out->failed; co_return; }
    Gun g; bool again = false; if (!readGun(self.inv, ids[0], weapon, &g)) { out->why = "gun"; ++out->failed; co_return; }
    for (auto& w : plan) again |= finishTaken(g, w);
    if (again) {                                                 // so a finish is changed on a new copy of the gun that gets everything the old one had
        Plan whole = planOf(g); for (auto& w : plan) for (auto& x : whole) if (x.slot == w.slot) x.part = w.part; if (!base) if (const Part* b = baseOf(g)) base = b->item;
        if (say) toast(L"Changing a finish takes a moment"); const u32 hand = inHand(ped);
        for (const Id& id : ids) { alignas(16) u64 k[4]{id.v[0], id.v[1]}; call<int>(N_REMOVE_GUN, ped, static_cast<void*>(k), kRemoved); }
        for (const double t = nowSec(); nowSec() - t < 1.5 && !mine().empty();) co_await wait{0.03};
        if (!mine().empty()) { out->why = "finish"; ++out->failed; co_return; }
        Job give; start(giveGun(ped, weapon, &give)); while (!give.done) co_await wait{};
        for (const double t = nowSec(); nowSec() - t < 1 && (ids = mine()).empty();) co_await wait{0.03};
        logf("guns: %08X replaced by a new one to change its finish: %s", weapon, give.ok ? "carried" : "not carried"); if (!give.ok || ids.empty()) { out->why = "lost"; ++out->failed; co_return; }
        if (hand == weapon) select(ped, weapon); plan = std::move(whole);
    }
    for (const Id& id : ids) {
        if (!(me() == ped)) { out->why = "switched"; ++out->failed; co_return; } if (!readGun(self.inv, id, weapon, &g)) continue;
        if (base) { u32 now = 0; for (auto& p : g.parts) if (!p.depth && p.slot == cat->baseSlot && p.on) now = p.item; if (now != base) { Job f; start(fitOne(self, ped, id, weapon, base, cat->baseSlot, &f)); while (!f.done) co_await wait{}; f.ok ? ++out->changed : ++out->failed; readGun(self.inv, id, weapon, &g); } }
        for (int round = 0; round < 2; ++round) for (auto& w : plan) {   // what a part needs may only go on later in the list
            const WmSlot* s = nullptr; for (int i = 0; i < cat->count; ++i) if (slotAt(*cat, i).slot == w.slot) s = &slotAt(*cat, i); if (!s) continue;
            const u32 now = onIn(g, w.slot); if (now == w.part || (!w.part && !now) || (!now && w.part == standardFor(*s))) continue;
            u16 need = 0, given = 0; if (const auto p = g_part.find(w.part); p != g_part.end()) need = p->second->needs;
            if (need) { for (auto& p : g.parts) if (p.on && counts(g, p)) if (const auto c = g_part.find(p.item); c != g_part.end()) given |= c->second->gives; }
            if (!round && (need & ~given) && plan.size() > 1) continue;
            for (int b = 0; b < 12; ++b) if ((need & ~given) & (1 << b)) for (int i = 0, hit = 0; i < cat->count && !hit; ++i) { const WmSlot& o = slotAt(*cat, i); for (int k = 0; o.palette < 0 && k < o.count && !hit; ++k) if (const WmPart& p = kWmParts[o.first + k]; p.gives & (1 << b)) {
                hit = 1; Job f; start(fitOne(self, ped, id, weapon, p.hash, o.slot, &f)); while (!f.done) co_await wait{}; if (f.ok) { given |= p.gives; if (*p.name && out->also.empty()) out->also = widen(p.name); } } }
            Job f; if (w.part) start(fitOne(self, ped, id, weapon, w.part, w.slot, &f)); else start(takeOne(self, id, weapon, w.slot, &f)); while (!f.done) co_await wait{};
            logf("guns: %08X in slot %08X of %08X: %s", w.part, w.slot, weapon, f.ok ? "on" : f.why.c_str()); if (f.ok) ++out->changed; else { ++out->failed; out->why = f.why; if (f.why == "off") co_return; }
            readGun(self.inv, id, weapon, &g);
        }
    }
    if (out->changed && inHand(ped) == weapon) { select(ped, kUnarmed); co_await wait{}; co_await wait{}; if (me() == ped) select(ped, weapon); }   // drawn again, so the game builds it with its new parts
}
const wchar_t* reason(const std::string& w) {
    if (w == "gun") return L"You aren't carrying that gun any more"; if (w == "noslot") return L"This gun has no place for that as it is now"; if (w == "finish") return L"The game wouldn't let go of the old finish";
    if (w == "lost") return L"The gun didn't come back. Give it to yourself again on the Weapons page"; if (w == "off") return L"Weapon parts are off right now. Try again later or restart the game"; if (w == "switched") return L"The character changed"; return L"The game didn't take it";
}
const wchar_t* cannot(Ent ped) { if (g_busy) return L"Still working on the last one"; if (!ped || call<bool>(N_DEAD, ped)) return L"Not right now"; return nullptr; }
Task change(u32 weapon, Plan plan, std::wstring done) {
    const Ent ped = me(); if (const wchar_t* e = cannot(ped)) { toast(e); co_return; } Busy b;
    closet::Self self; start(closet::findSelf(&self)); while (!self.done) co_await wait{}; if (self.error) { toast(self.error); co_return; }
    Result r; Job j; start(build(self, ped, weapon, 0, std::move(plan), true, &r, &j)); while (!j.done) co_await wait{};
    if (r.failed && !r.changed) toast(reason(r.why)); else if (r.failed) toast(done + L", but " + std::to_wstring(r.failed) + (r.failed == 1 ? L" part" : L" parts") + L" didn't go on");
    else toast(!r.changed ? L"It already has that" : r.also.empty() ? done : done + L", with " + r.also);
}

// ---- loadouts: "hand|weapon:base:slot=part,...|weapon:..."
Book g_loadouts(L"loadouts.txt");
struct Kit { u32 weapon = 0, base = 0; Plan plan; }; struct Loadout { u32 hand = 0; std::vector<Kit> kits; };
u32 hexOf(const std::string& s) { return u32(strtoul(s.c_str(), nullptr, 16)); }
Loadout loadoutOf(const std::string& d) {
    Loadout l; std::istringstream in(d); std::string f; std::getline(in, f, '|'); l.hand = hexOf(f);
    while (std::getline(in, f, '|')) { Kit k; std::istringstream k1(f); std::string w, b, p; std::getline(k1, w, ':'); std::getline(k1, b, ':'); k.weapon = hexOf(w); k.base = hexOf(b); while (std::getline(k1, p, ',')) if (const size_t e = p.find('='); e != std::string::npos) k.plan.push_back({hexOf(p), hexOf(p.substr(e + 1))}); if (k.weapon) l.kits.push_back(std::move(k)); }
    return l;
}
std::vector<u32> onBody(Ent ped) { std::vector<u32> o; for (auto& [w, n] : g_names) if (w != kUnarmed && carried(ped, w)) o.push_back(w); std::sort(o.begin(), o.end()); return o; }
Task keepLoadout(std::wstring name, bool over) {
    const Ent ped = me(); if (const wchar_t* e = cannot(ped)) { toast(e); co_return; } Busy b;
    closet::Self self; start(closet::findSelf(&self)); while (!self.done) co_await wait{}; if (self.error) { toast(self.error); co_return; }
    const auto have = onBody(ped); if (have.empty()) { toast(L"You aren't carrying any weapons"); co_return; }
    const auto owned = ownedGuns(self); char t[40]; snprintf(t, sizeof t, "%08X", inHand(ped)); std::string d = t; std::wstring first;
    for (u32 w : have) {
        Gun g; for (auto& o : owned) if (o.weapon == w && readGun(self.inv, o.id, w, &g)) break; u32 body = 0; if (g.g) for (auto& p : g.parts) if (!p.depth && p.slot == g.g->baseSlot && p.on) body = p.item;
        snprintf(t, sizeof t, "|%08X:%08X:", w, body); d += t; bool c = false; if (g.g && !g.parts.empty()) for (auto& x : planOf(g)) { snprintf(t, sizeof t, "%s%08X=%08X", c ? "," : "", x.slot, x.part); d += t; c = true; }
        if (first.empty() || w == inHand(ped)) first = nameOf(w); co_await wait{};
    }
    const std::wstring got = over ? (g_loadouts.replace(name, d) ? name : L"") : g_loadouts.add(name, first, d); toast(got.empty() ? L"It couldn't be saved" : got + L" saved, " + std::to_wstring(have.size()) + (have.size() == 1 ? L" weapon" : L" weapons"));
}
Task putOn(std::wstring name, Loadout l) {
    const Ent ped = me(); if (const wchar_t* e = cannot(ped)) { toast(e); co_return; } if (sys::missionActive()) { toast(L"Not during a mission"); co_return; } Busy b;
    closet::Self self; start(closet::findSelf(&self)); while (!self.done) co_await wait{}; if (self.error) { toast(self.error); co_return; }
    std::erase_if(l.kits, [](const Kit& k) { return !call<bool>(N_VALID, k.weapon); }); if (l.kits.empty()) { toast(L"This version of the game has none of those weapons"); co_return; }
    auto wanted = [&](u32 w) { return std::any_of(l.kits.begin(), l.kits.end(), [&](auto& k) { return k.weapon == w; }); }; std::set<int> kinds; for (auto& k : l.kits) if (const int c = sys::carryClass(k.weapon); c >= 1 && c <= 3) kinds.insert(c);
    for (int kind : kinds) for (int go = 0; go < 6; ++go) {      // make room, one kind at a time
        const auto now = onBody(ped); if (std::none_of(now.begin(), now.end(), [&](u32 w) { return !wanted(w) && sys::carryClass(w) == kind; })) break;
        call(N_REMOVE_KIND, ped, kind, u64(0)); std::vector<u32> left = now; for (const double t = nowSec(); nowSec() - t < 1 && left == now;) { co_await wait{0.03}; left = onBody(ped); }
        if (left == now) break;
        bool other = false; for (u32 w : now) if (std::find(left.begin(), left.end(), w) == left.end() && sys::carryClass(w) != kind && !wanted(w)) { other = true; Job g; start(giveGun(ped, w, &g)); while (!g.done) co_await wait{}; } if (other) break;
    }
    int got = 0, bad = 0; Result r;
    for (auto& k : l.kits) { if (!(me() == ped)) { toast(L"Stopped: the character changed"); co_return; } if (!carried(ped, k.weapon)) { Job g; start(giveGun(ped, k.weapon, &g)); while (!g.done) co_await wait{}; if (!g.ok) { ++bad; continue; } co_await wait{0.1}; } ++got; if (k.plan.empty()) continue; Job j; start(build(self, ped, k.weapon, k.base, k.plan, false, &r, &j)); while (!j.done) co_await wait{}; }
    if (l.hand && carried(ped, l.hand)) select(ped, l.hand);
    toast(name + (bad ? L", but " + std::to_wstring(bad) + (bad == 1 ? L" weapon" : L" weapons") + L" didn't fit" : r.failed ? L", but " + std::to_wstring(r.failed) + (r.failed == 1 ? L" part" : L" parts") + L" didn't go on" : L""));
}

// ---- what the pages show
struct Row { u32 weapon; bool hand; int extras; std::map<u32, u32> on; }; struct View { const wchar_t* error = nullptr; std::vector<Row> guns; };
std::mutex g_lock; std::shared_ptr<const View> g_view; std::atomic<double> g_want{-10};
std::shared_ptr<const View> view() { g_want = nowSec(); std::lock_guard l(g_lock); return g_view; }
bool g_reading = false; std::mt19937 g_rng{std::random_device{}()};
Task look() {
    struct Off { ~Off() { g_reading = false; } } off; auto v = std::make_shared<View>(); const Ent ped = me(); closet::Self self; start(closet::findSelf(&self)); while (!self.done) co_await wait{};
    if (self.error) v->error = self.error;
    else { std::set<u32> seen; const u32 hand = inHand(ped); for (auto& o : ownedGuns(self)) { Gun g; if (!gunOf(o.weapon) || !seen.insert(o.weapon).second || !readGun(self.inv, o.id, o.weapon, &g)) continue; Row r{o.weapon, o.weapon == hand, 0, {}};
        for (int i = 0; i < g.g->count; ++i) { const WmSlot& s = slotAt(*g.g, i); const u32 on = onIn(g, s.slot); r.on[s.slot] = on; r.extras += effective(s, on) != standardFor(s); } v->guns.push_back(std::move(r)); co_await wait{}; }
        std::stable_sort(v->guns.begin(), v->guns.end(), [](auto& a, auto& b) { return a.hand > b.hand; }); }
    std::lock_guard l(g_lock); g_view = v;
}
const Row* rowOf(const std::shared_ptr<const View>& v, u32 w) { if (v) for (auto& r : v->guns) if (r.weapon == w) return &r; return nullptr; }
Items waiting(const std::shared_ptr<const View>& v) { if (!v) return {info(L"Looking at your guns\u2026", L"")}; if (v->error) return {info(v->error, L"", L"Only Jason and Lucia keep weapon parts.")}; return {}; }
std::wstring effect(const WmPart& p) { std::wstring o; for (auto [n, v] : {std::pair{L"handling", int(p.handling)}, {L"accuracy", int(p.accuracy)}, {L"range", int(p.range)}}) if (v) o += (o.empty() ? L"" : L", ") + std::wstring(n) + (v > 0 ? L" +" : L" \u2212") + std::to_wstring(abs(v)); if (!o.empty()) o[0] = towupper(o[0]); return o; }
Items slotPage(u32 weapon, int slot) {
    const auto v = view(); if (Items w = waiting(v); !w.empty()) return w; const Row* r = rowOf(v, weapon); if (!r) return {info(L"You aren't carrying this gun any more", L"")};
    const WmSlot& s = kWmSlots[slot]; const auto at = r->on.find(s.slot); const u32 on = effective(s, at == r->on.end() ? 0 : at->second); Items o;
    for (auto& w : waysFor(s)) { Item i = action(w.name, [weapon, sl = s.slot, w] { start(change(weapon, {{sl, w.id}}, w.name)); }); if (w.part) { i.hint = effect(*w.part); if (w.part->needs) i.hint += (i.hint.empty() ? L"" : L". ") + std::wstring(L"What it needs goes on with it"); }
        i.icon = s.finish ? 0xE790 : 0xE90F; if (w.id == on) { i.value = [] { return std::wstring(L"Fitted"); }; i.icon = 0xE73E; } i.picture = picture(weapon); o.push_back(i); }
    return o;
}
enum Aim { Handling, Accuracy, Range, Anything, Standard };
Plan planFor(const WmWeapon& g, Aim a) {
    Plan o; for (int i = 0; i < g.count; ++i) {
        const WmSlot& s = slotAt(g, i); if (a == Standard) { o.push_back({s.slot, standardFor(s)}); continue; } if (s.finish) continue;   // new finishes would mean a new gun each time
        const auto ways = waysFor(s); if (ways.empty()) continue; const Way* best = &ways[0]; int most = -100000; if (a == Anything) best = &ways[g_rng() % ways.size()]; else for (auto& w : ways) { const WmPart* p = w.part; const int k = !p ? 0 : a == Handling ? p->handling : a == Accuracy ? p->accuracy : p->range, rest = p ? p->handling + p->accuracy + p->range - k : 0; if (k * 100 + rest > most) most = k * 100 + rest, best = &w; }
        o.push_back({s.slot, best->id});
    }
    return o;
}
Item slotLink(u32 weapon, const Row& r, int slot, std::wstring label) {
    const WmSlot& s = kWmSlots[slot]; const auto at = r.on.find(s.slot); const u32 on = effective(s, at == r.on.end() ? 0 : at->second); std::wstring now; size_t n = 0; for (auto& w : waysFor(s)) { ++n; if (w.id == on) now = w.name; } if (now.empty()) now = on ? L"Special" : std::to_wstring(n);
    Item i = link(sentence(label), [weapon, slot] { return slotPage(weapon, slot); }); i.value = [now] { return now; }; i.icon = s.finish ? 0xE790 : 0xE90F; i.picture = picture(weapon); return i;
}
Items regionPage(u32 weapon, std::wstring region) {
    const auto v = view(); if (Items w = waiting(v); !w.empty()) return w; const Row* r = rowOf(v, weapon); const WmWeapon* g = gunOf(weapon); if (!r || !g) return {info(L"You aren't carrying this gun any more", L"")};
    Items o; for (int i = 0; i < g->count; ++i) if (const WmSlot& s = slotAt(*g, i); s.finish && half(s, false) == region) o.push_back(slotLink(weapon, *r, g->first + i, half(s, true))); return o;
}
Items gunPage(u32 weapon) {
    const auto v = view(); if (Items w = waiting(v); !w.empty()) return w; const Row* r = rowOf(v, weapon); const WmWeapon* g = gunOf(weapon); if (!r || !g) return {info(L"You aren't carrying this gun any more", L"")};
    Items o; std::vector<std::pair<std::wstring, std::vector<int>>> regions; int parts = 0;
    for (int i = 0; i < g->count; ++i) { const WmSlot& s = slotAt(*g, i); if (!s.finish) { o.push_back(slotLink(weapon, *r, g->first + i, half(s, true))); ++parts; } else { const std::wstring n = half(s, false); auto it = std::find_if(regions.begin(), regions.end(), [&](auto& x) { return x.first == n; }); if (it == regions.end()) regions.push_back({n, {g->first + i}}); else it->second.push_back(g->first + i); } }
    for (auto& [n, l] : regions) { if (l.size() == 1) { o.push_back(slotLink(weapon, *r, l[0], n)); continue; } int set = 0; for (int k : l) { const auto at = r->on.find(kWmSlots[k].slot); set += at != r->on.end() && at->second; } Item i = link(sentence(n), [weapon, n = n] { return regionPage(weapon, n); }); i.icon = 0xE790; i.picture = picture(weapon); if (set) i.value = [set] { return std::to_wstring(set) + L" changed"; }; o.push_back(i); }
    auto quick = [&](const wchar_t* l, wchar_t icon, Aim a, const wchar_t* h) { Item i = action(l, [weapon, a, l] { start(change(weapon, planFor(*gunOf(weapon), a), l)); }, h); i.icon = icon; i.picture = picture(weapon); o.push_back(i); return &o.back(); };
    if (parts > 1) { quick(L"Best accuracy", 0xE74A, Accuracy, L"The parts that add the most accuracy."); quick(L"Best handling", 0xE74A, Handling, L"The parts that make it quickest to aim."); quick(L"Best range", 0xE74A, Range, L"The parts that reach furthest."); quick(L"Random parts", 0xE8B1, Anything, L"Keeps the camo and colours."); }
    quick(L"Back to standard", 0xE7A7, Standard, L"The parts it came with, and no camo or colours.")->confirm = true; return o;
}
}  // namespace

std::wstring picture(u32 w) { const u64 k = picture_keys::lookup(picture_keys::weapons, w); if (!k) return L""; wchar_t b[24]; swprintf_s(b, L"key:%016llX", k); return b; }
Items workshopPage() {
    const auto v = view(); if (Items w = waiting(v); !w.empty()) return w; Items o;
    for (auto& r : v->guns) { Item i = link(nameOf(r.weapon), [w = r.weapon] { return gunPage(w); }, L"Attachments, camo and colours. They stay on the gun, in your save too."); i.icon = 0xF272; i.picture = picture(r.weapon); const std::wstring t = r.hand ? L"In your hand" : r.extras ? std::to_wstring(r.extras) + L" changed" : L""; if (!t.empty()) i.value = [t] { return t; }; o.push_back(i); }
    if (o.empty()) o.push_back(info(L"No guns that take parts", L"", L"Give yourself one on the Weapons page first.")); return o;
}
Items loadoutPage() {
    return bookPage({&g_loadouts, L"Save what I'm carrying\u2026", L"Every weapon on you, with its parts, camo and colours. Type a name.", L"Swaps what you carry for these. Press F4 to give it a hotkey.", L"Replace with what I'm carrying", L"No saved loadouts yet", 0xF272,
        [](std::wstring n) { post([n] { start(keepLoadout(n, false)); }); }, [](Book::Entry e) { start(putOn(e.name, loadoutOf(e.data))); }, [](std::wstring n) { start(keepLoadout(n, true)); },
        [](const Book::Entry& e) { const size_t n = loadoutOf(e.data).kits.size(); return std::to_wstring(n) + (n == 1 ? L" weapon" : L" weapons"); }, [](const Book::Entry& e) { const Loadout l = loadoutOf(e.data); return picture(l.hand && std::any_of(l.kits.begin(), l.kits.end(), [&](auto& k) { return k.weapon == l.hand; }) ? l.hand : l.kits.empty() ? 0 : l.kits[0].weapon); }});
}
void tick(double t, Ent ped) { if (!ped || t - g_want > 1.5) return; if (g_busy || g_reading || t < g_next) return; g_next = t + 0.7; g_reading = true; start(look()); }
void init(const std::vector<std::pair<u32, std::wstring>>& names) {
    for (auto& [h, n] : names) g_names.emplace(h, n); for (auto& p : kWmParts) g_part.emplace(p.hash, &p); g_names.emplace(0x5DDF8E20, L"Hauners H-AT (story version)"); g_loadouts.load(); int un = 0; for (auto& g : kWmWeapons) un += !g_names.count(g.weapon);
    logf("guns: %zu can be customised, %d without a name", std::size(kWmWeapons), un);
}
}  // namespace guns
