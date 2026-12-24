// The way in and back (the game's own lead switch, a parked lead, held autosaves) was found by ViceHook and Kerosene (MIT): see
// licenses\NOTICE.md. A save made while you are somebody else has no lead in it and may load as the other one, so the
// game's autosaves wait until you are back, and nothing here ever deletes Jason or Lucia.
#include "morph.h"
#include "systems.h"
#include <algorithm>
#include <memory>
#include <mutex>
#include <random>
using namespace game;

namespace morph {
namespace {
constexpr u64 N_ME = 0x6471F11FF69D8A77, N_INDEX = 0x26A8372BB81C7A4F, N_BECOME = 0x0AB768C90340657C, N_WHO = 0xE14D40F7F7B2B95D, N_EXISTS = 0xD1F0E9882BD42914, N_DELETE = 0x42E65B68B32C7387, N_MISSION_ENTITY = 0xF7D1A79123E63D77;
constexpr u64 N_VISIBLE = 0x37B27ED0E86B4B03, N_COLLISION = 0xF6BAC47309907DF6, N_FREEZE = 0x294E68AB82610485, N_INVINCIBLE = 0x3BD903475A3C78C9, N_COORDS = 0x6C660BB25792A0F9, N_SET_COORDS = 0x53E25C7ADC65CCAE, N_SET_HEADING = 0xBA3B9AE430D463F9, N_HEADING = 0x91D0AAF83DCF226A;
constexpr u64 N_MODEL_VALID = 0xF848F103C6D37271, N_IS_PED_MODEL = 0x292E82253C0F6216, N_REQUEST_MODEL = 0x9DB903CF05D701C5, N_MODEL_LOADED = 0x622A2E49ED7C4747, N_RELEASE_MODEL = 0xD742B065B5269106;
constexpr u64 N_IN_VEHICLE = 0xE2DA35F466854298, N_DEAD = 0x18AFB44582A4E077, N_FADED_OUT = 0x20D007B80AB8D37F, N_SWITCHING = 0xAD6886E212DF34E0, N_AUTOSAVE = 0xC558FB942845F764;
constexpr u64 N_RECORD_OF = 0xCFF4391AEED220A9, N_PED_OF = 0x9351E011CE38F58E, N_FORCE = 0x88668B8DF3523C56;
constexpr u32 kJason = 0x072B3FF4, kLucia = 0xD058819F;

std::vector<Model> g_all; std::wstring (*g_picture)(const std::wstring&) = nullptr;
std::mutex g_lock; std::wstring g_name; std::atomic<int> g_state{0};   // 0 yourself, 1 somebody else; the name is under the lock
Ent g_own, g_body; u32 g_who = 0; bool g_busy = false, g_died = false, g_mission = false; double g_again = 0, g_save = 0, g_saveNext = 0; Ent g_last; std::mt19937 g_rng{std::random_device{}()};
struct Busy { Busy() { g_busy = true; } Busy(const Busy&) = delete; ~Busy() { g_busy = false; } };

Ent me() { return call<Ent>(N_ME); } bool exists(Ent e) { return e && call<bool>(N_EXISTS, e); } bool riding(Ent e) { return call<bool>(N_IN_VEHICLE, e, false, false, false); }
const wchar_t* leadName(u32 who) { return who == kLucia ? L"Lucia" : L"Jason"; }
void park(Ent e, bool on) { call(N_VISIBLE, e, !on); call(N_COLLISION, e, !on, !on, false); call(N_FREEZE, e, on); call(N_INVINCIBLE, e, on); }
void remove(Ent e) { if (!exists(e) || e == g_own || e == me()) return; const u32 who = call<u32>(N_WHO, e); if (who == kJason || who == kLucia) return; alignas(16) Ent ref = e; call(N_MISSION_ENTITY, e, true, true); call(N_DELETE, &ref); }
void put(Ent e, V3 at, float heading) { at.w = 0; call(N_SET_COORDS, e, at, false, false, false, -1.f); call(N_SET_HEADING, e, heading); }
void drop() { g_own = g_body = {}; g_died = g_mission = false; g_state = 0; holdAutosaves(false); }
struct Job { bool done = false, ok = false; Ent ped; const char* error = nullptr; };
Task control(Ent e, Job* j) {                                    // the call the game's own lead switch makes
    call(N_BECOME, call<int>(N_INDEX), e, false, true, false);
    for (const double t = nowSec(); nowSec() - t < 1.5 && !(me() == e);) co_await wait{}; j->ok = me() == e; j->done = true;
}
Task lead(u32 who, Job* j) {                                     // when the parked one has gone: the one the game keeps for the story
    const Ent rec = call<Ent>(N_RECORD_OF, who); if (rec) { j->ped = call<Ent>(N_PED_OF, rec); if (!exists(j->ped)) { call<Ent>(N_FORCE, rec); for (const double t = nowSec(); nowSec() - t < 4 && !exists(j->ped);) { co_await wait{0.05}; j->ped = call<Ent>(N_PED_OF, rec); } } }
    j->ok = exists(j->ped); j->done = true;
}
const wchar_t* cannot(Ent ped) {
    if (!ped || call<bool>(N_DEAD, ped) || call<bool>(N_FADED_OUT) || call<bool>(N_SWITCHING)) return L"Not right now"; if (sys::missionActive()) return L"Not during a mission";
    if (riding(ped)) return L"Get out of the vehicle first"; return autosaving() ? L"The game is saving. Try again in a moment" : nullptr;
}
Task become(std::wstring model, std::wstring title) {
    if (g_busy) co_return; Busy b; const u64 k = modelKey(narrow(model).c_str()); Ent was = me(); if (const wchar_t* e = cannot(was)) { toast(e); co_return; }
    if (!g_own) { const u32 who = call<u32>(N_WHO, was); if (who != kJason && who != kLucia) { toast(L"Switch to Jason or Lucia first"); co_return; } g_who = who; }
    if (!call<bool>(N_MODEL_VALID, k) || !call<bool>(N_IS_PED_MODEL, k)) { toast(L"No character is called \u201C" + model + L"\u201D"); co_return; }
    if (!holdAutosaves(true)) { toast(L"Not available: autosaves can't be held back, and that could harm your save"); co_return; }
    struct Undo { bool on = true; ~Undo() { if (on && !g_own) holdAutosaves(false); } } undo;
    call(N_REQUEST_MODEL, k); for (const double t = nowSec(); !call<bool>(N_MODEL_LOADED, k) && nowSec() - t < 10;) co_await wait{};
    if (!(me() == was)) { call(N_RELEASE_MODEL, k); co_return; }
    const V3 at = call<V3>(N_COORDS, was, false, false); const float h = call<float>(N_HEADING, was); auto made = std::make_shared<Job>();   // shared: the game may answer after this has given up
    sys::spawnPed(k, at + V3{0, 0, 0.3f}, h, [made](Ent e, const char* err) { made->ped = e; made->error = err; made->done = true; }); while (!made->done) co_await wait{}; call(N_RELEASE_MODEL, k);
    if (made->error || !exists(made->ped)) { toast(L"The game wouldn't make " + title); co_return; }
    const Ent body = made->ped; call(N_MISSION_ENTITY, body, true, true); was = me();
    if (const wchar_t* e = !(was == g_body) && g_own ? L"Not right now" : cannot(was)) { remove(body); toast(e); co_return; }   // something may have started meanwhile
    call(N_VISIBLE, body, true); const bool first = !g_own; if (first) { g_own = was; park(g_own, true); } else park(was, true);
    const Ent before = g_body; g_body = body; Job c; start(control(body, &c)); while (!c.done) co_await wait{};
    if (!c.ok) { const Ent now = me(); if (now == g_own || now == before) park(now, false); g_body = before; if (first) { park(was, false); drop(); } remove(body); toast(L"The game wouldn't let you be " + title); co_return; }
    call(N_VISIBLE, body, true); if (before) remove(before); { std::lock_guard l(g_lock); g_name = title; } g_state = 1; g_died = g_mission = false; undo.on = false;
    logf("play as: %s, %s waits", narrow(model).c_str(), g_who == kLucia ? "Lucia" : "Jason"); toast(L"You're " + title + (first ? std::wstring(L". Autosaves wait until you're ") + leadName(g_who) + L" again" : L""));
}
Task back(bool say) {
    if (g_busy) co_return; Busy b; const Ent body = me(); if (!g_own) { if (say) toast(L"You're already yourself"); co_return; }
    if (!body || !(body == g_body)) co_return; if (riding(body)) { if (say) toast(L"Get out of the vehicle first"); co_return; }
    if (call<bool>(N_DEAD, body) || call<bool>(N_FADED_OUT)) { if (say) toast(L"Not right now"); co_return; }
    if (!exists(g_own)) { logf("play as: the parked character is gone, asking the story for %08X", g_who); Job j; start(lead(g_who, &j)); while (!j.done) co_await wait{}; if (!j.ok) { g_again = nowSec() + 20; toast(std::wstring(leadName(g_who)) + L" couldn't be found. Load a save, without saving first"); co_return; } g_own = j.ped; }
    const V3 at = call<V3>(N_COORDS, body, false, false); const float h = call<float>(N_HEADING, body); const Ent own = g_own; put(own, at, h); park(body, true); park(own, false); put(own, at, h);
    Job c; start(control(own, &c)); while (!c.done) co_await wait{};
    if (!c.ok) { park(own, true); if (me() == body) park(body, false); g_again = nowSec() + 5; toast(L"The game wouldn't switch you back. Trying again soon"); co_return; }
    park(own, false); drop(); remove(body); if (heldAutosave()) { g_save = nowSec() + 12; g_saveNext = nowSec() + 1; } logf("play as: back"); toast(std::wstring(L"You're ") + leadName(g_who) + L" again");
}
bool offered(const Model& m) { return m.group != L"Player & Protagonists" && m.model.compare(0, 12, L"player_story"); }
Item personItem(const Model& m) {
    Item i = action(m.title, [m] { start(become(m.model, m.title)); }, m.group.find(L"Water") != std::wstring::npos ? L"Be in deep water first. It can't live on land." : m.model); if (g_picture) i.picture = g_picture(m.model); return i;
}
void random(bool animal) { std::vector<const Model*> l; for (auto& m : g_all) if (offered(m) && (m.group.compare(0, 8, L"Animals:") == 0) == animal && (!animal || m.group.find(L"Water") == std::wstring::npos)) l.push_back(&m); if (!l.empty()) { const Model& m = *l[g_rng() % l.size()]; start(become(m.model, m.title)); } }
}  // namespace

bool away() { return g_state != 0; }
Ent waiting() { return g_own; }
void goBack() { start(back(true)); }
void tick(double t, Ent ped) {
    if (g_save && t > g_saveNext) {                              // the autosave the game asked for while you were away
        g_saveNext = t + 1; if (t > g_save || g_own) g_save = 0; else if (ped && !sys::missionActive() && !autosaving() && call<bool>(N_AUTOSAVE)) { g_save = 0; logf("play as: the autosave that waited is being made"); }
    }
    if (!g_own || g_busy || !ped) { g_last = ped; return; }
    if (!(ped == g_body)) {                                      // the game chose: a mission's own switch, or another save
        heldAutosave(); const bool same = ped == g_own; if (exists(g_own)) park(g_own, false); const Ent body = g_body; logf("play as: the game switched back%s", same ? "" : ", to somebody else"); drop(); remove(body); return;
    }
    static double next = 0; const bool changed = !(ped == g_last); g_last = ped;
    if (changed || t > next) {                                   // he stays hidden, near you, so the story doesn't put him away
        next = t + 1; if (exists(g_own)) { park(g_own, true); V3 c = call<V3>(N_COORDS, ped, false, false); c.z -= 25; c.w = 0; call(N_SET_COORDS, g_own, c, true, true, false, -1.f); }
    }
    if (call<bool>(N_DEAD, ped)) { g_died = true; return; }
    if (sys::missionActive()) g_mission = true;
    if ((g_died || g_mission) && t > g_again && !call<bool>(N_FADED_OUT) && !riding(ped)) { g_again = t + 3; start(back(false)); }
}
Items page() {
    Items o; const bool on = away(); std::wstring name; { std::lock_guard l(g_lock); name = g_name; } const wchar_t* who = leadName(g_who);
    if (on) { Item b = action(std::wstring(L"Back to ") + who, goBack, L"Puts you back where you are now."); b.icon = 0xE7A7; b.id = L"play:back"; o.push_back(b); o.push_back(info(L"You are", name, L"Autosaves wait until you're back. Don't save from the pause menu meanwhile: that save could start as the other character.")); }
    Item p = action(L"Random person", [] { random(false); }, L"You change back by yourself when you die or a mission starts. Autosaves wait until then."), a = action(L"Random animal", [] { random(true); }); p.icon = a.icon = 0xE8B1; o.push_back(p); o.push_back(a);
    Item t = input(L"Type a model name\u2026", [](const std::wstring& s) { std::wstring m = s; for (auto& c : m) c = towlower(c); if (!m.compare(0, 12, L"player_story")) return toast(L"Use the game's own character switch for that"); post([m, s] { start(become(m, s)); }); }); t.icon = 0xE721; o.push_back(t);
    std::vector<std::pair<std::wstring, int>> groups; for (auto& m : g_all) if (offered(m)) { auto it = std::find_if(groups.begin(), groups.end(), [&](auto& g) { return g.first == m.group; }); if (it == groups.end()) groups.push_back({m.group, 1}); else ++it->second; }
    std::stable_partition(groups.begin(), groups.end(), [](auto& g) { return !g.first.compare(0, 8, L"Animals:"); });
    for (auto& [g, n] : groups) { Item i = link(g, [g = g] { Items l; for (auto& m : g_all) if (m.group == g) l.push_back(personItem(m)); return l; }); i.value = [n = n] { return std::to_wstring(n); }; o.push_back(i); }
    return o;
}
void init(std::vector<Model> all, std::wstring (*picture)(const std::wstring&)) { g_all = std::move(all); g_picture = picture; }
}  // namespace morph
