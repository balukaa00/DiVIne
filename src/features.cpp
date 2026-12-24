// Everything the trainer does, and the menu pages for it.
#include "body.h"
#include "closet.h"
#include "crowd.h"
#include "items.h"
#include "locked.h"
#include "markers.h"
#include "menu.h"
#include "modshop.h"
#include "guns.h"
#include "morph.h"
#include "picturekeys.h"
#include "pictures.h"
#include "pad.h"
#include "paths.h"
#include "record.h"
#include "shortcuts.h"
#include "systems.h"
#include "theme.h"
#include <algorithm>
#include <cmath>
#include <cwctype>
#include <deque>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <sstream>
using namespace game;

// ------------------------------------------------------------------ natives
namespace {
constexpr u64 N_CREATE_CAMERA = 0x15B993B9A8320786, N_DESTROY_CAM = 0x2802AEBAB1981F49, N_CAM_COORD = 0xF467A691A6ACDFDF, N_CAM_ROT = 0xA7D6A859FDAD2D4A;
constexpr u64 N_RENDER_CAMS = 0x1B6BD1B0CCD7EE98, N_SET_CAM_ACTIVE = 0x9EC7FF3778D6A435, N_SET_CAM_COORD = 0x611B6219061182BE, N_SET_CAM_ROT = 0xF52878E69C20597E, N_SET_CAM_FOV = 0x77262BD6D89991A6;
constexpr u64 N_FADED_OUT = 0x20D007B80AB8D37F, N_SWITCHING = 0xAD6886E212DF34E0;
constexpr u64 N_CLOCK_H = 0x3D4E6E6637D30DF7, N_CLOCK_M = 0x47DC2440B1E9DDCE, N_PAUSE_CLOCK = 0x6D40C881B2E5A6F3, N_SET_CLOCK = 0x04D21127C5AD3A60;
constexpr u64 N_DELETE = 0x42E65B68B32C7387, N_MISSION_ENTITY = 0xF7D1A79123E63D77, N_EXISTS = 0xD1F0E9882BD42914, N_FREEZE = 0x294E68AB82610485, N_COORDS = 0x6C660BB25792A0F9;
constexpr u64 N_HEADING = 0x91D0AAF83DCF226A, N_HEALTH = 0x158C3F087DC97878, N_MAX_HEALTH = 0x92E8F3C3EA28A89F, N_SPEED = 0x5ACC207E04945AEF, N_VELOCITY = 0x27306B56B7FA2D4E;
constexpr u64 N_DEAD = 0x18AFB44582A4E077, N_IN_AIR = 0xB68DFF497791C813, N_CAN_DAMAGE = 0x46F179E0F2F92ADD, N_COLLISION = 0xF6BAC47309907DF6;
constexpr u64 N_SET_COORDS = 0x53E25C7ADC65CCAE, N_SET_HEADING = 0xBA3B9AE430D463F9, N_SET_HEALTH = 0x742054EA53D89812, N_INVINCIBLE = 0x3BD903475A3C78C9, N_SET_VELOCITY = 0x91692E90E3664484, N_VISIBLE = 0x37B27ED0E86B4B03;
constexpr u64 N_EXPLOSION = 0x6256DACF8290A709, N_WAYPOINT_ON = 0x3954A11BDFD4E440, N_WAYPOINT_AT = 0x3C0878C4D64CF2F8;
constexpr u64 N_CLEAR_AREA = 0x15882A4EC477D569, N_CLEAR_OVERRIDE = 0x9001C33C7F5C670E, N_CLEAR_PERSIST = 0xECE1B51627A201A3, N_LIGHTNING = 0xAEF05F7FC9624A4D, N_GROUND_Z = 0x9CE61954D5D63565;
constexpr u64 N_SNOW = 0x670513015E5CCC78, N_TIME_SCALE = 0xAF7AB7A9697D509F, N_WEATHER = 0x01F6A4A5A6E8B0E5, N_WIND = 0x23FB56602FF3D27D, N_RANDOM_WEATHER = 0x1354C38D91A58041;
constexpr u64 N_CLEAR_DIRT = 0x597BAD5A9A7A26AA, N_CLEAR_WET = 0x255BC181638DF889, N_OUTFIT_DIRT = 0x93CA7214A2F6FBF2, N_GROUP_OF = 0x4B18598A0E9D1ECC, N_JOIN_GROUP = 0x9A24CE4A60CB7F01;
constexpr u64 N_VEHICLE_OF = 0xE5D157829F6B52FE, N_IN_VEHICLE = 0xE2DA35F466854298, N_RAGDOLL = 0xA95AB1D54ED7C88F, N_PED_FLAG = 0x40BE3B9CE6EC01B3, N_INTO_VEHICLE = 0x61E3F9C208A4F29D;
constexpr u64 N_PED_DENSITY = 0x20E10293D13ADD21, N_CAR_DENSITY = 0x03D84ECC9F9C8B14, N_PARKED_DENSITY = 0xC729E2B501205689, N_RANDOM_DENSITY = 0x6F1E15F3E06E2BBB;
constexpr u64 N_PLAYER_PED = 0x6471F11FF69D8A77, N_PLAYER_INDEX = 0x26A8372BB81C7A4F, N_CLEAR_WANTED = 0x6D738559B1B46693, N_SET_WANTED = 0x88C97E5E37D82C5F, N_GET_WANTED = 0xF6740262543ACD06;
constexpr u64 N_SET_MAX_WANTED = 0x11DC91E6D75B42D3, N_GET_MAX_WANTED = 0x1D4867B52FB3052E, N_ALL_IGNORE = 0x76DA47ADCB9CF589, N_POLICE_IGNORE = 0x3CDC5451252F7504;
constexpr u64 N_BREATH = 0xF646A4510EBC893F, N_EXPLOSIVE_AMMO = 0xFC2FB742A0E6A6F3, N_MOVE_SPEED = 0x80F03F9F84F9BF26, N_MOVE_SPEED_RESET = 0x4670BDA1B8A2937B;
constexpr u64 N_MODEL_VALID = 0xF848F103C6D37271, N_IS_PED_MODEL = 0x292E82253C0F6216, N_IS_CAR_MODEL = 0xD21824F5CAB09D98, N_REQUEST_MODEL = 0x9DB903CF05D701C5, N_MODEL_LOADED = 0x622A2E49ED7C4747, N_RELEASE_MODEL = 0xD742B065B5269106;
constexpr u64 N_SCENE_START = 0x40D0E830AEC0755A, N_SCENE_LOADED = 0xA3F8F868F6F608E4, N_SCENE_STOP = 0x63C1863CA574FEE6, N_REQUEST_COLLISION = 0x9D5FCC36F5C8DF0E;
constexpr u64 N_CLEAR_TASKS = 0xE9500D321E10C3ED, N_COMBAT = 0xF8453B7B0E991B7B, N_WANDER = 0x62CC82FFB7FEBD6A, N_DRIVE_TO = 0x9A6288581D5D55D0;
constexpr u64 N_EXPLODE_CAR = 0x13A896288A231261, N_TOP_SPEED = 0x8B353295CA526C73, N_POWER = 0xAD41E5E73182066B, N_CAR_DIRT = 0x116EA2F58A73CB9F, N_ENGINE = 0x3465D18749B305EB, N_FIX = 0x562E51A9867EED7D, N_FORWARD = 0x60ED09180606D50B, N_UPRIGHT = 0xFE1F80AD8D9CCCDA, N_NITROUS = 0xF8608BD96BB7A1E7;
constexpr u64 N_WEAPON_VALID = 0xA30CCB4C6C838EE9, N_AMMO = 0xB97496400434A90C, N_CLIP = 0x494358BE0455E1F9;
constexpr u64 N_FUEL = 0x9D3825FF88C2ACF0, N_SET_FUEL = 0x27AF2B2CB362AC7B, N_MIN_FUEL = 0x6B5AE56CDDA2D72A;
constexpr u64 N_LOCKS = 0xF8A2AA2669087595, N_NEEDS_KEY = 0xE0EF4FFB6A7C23C7, N_IMMOBILIZER = 0xEF7185CF3B34C7C6, N_HOTWIRE = 0xE645C63385285F13, N_ALARM = 0xAF1B44ADE11A2AB3;
constexpr u64 N_ENTERING = 0x27C85A0306D96E51, N_SEAT_FREE = 0x355B131B1FAD3E4E, N_NEAREST_CAR = 0xC9BAE7E4AD0BA2FC, N_MODEL_OF = 0x6DEF2C9A2589560C;
constexpr float kPi = 3.14159265f;

// ------------------------------------------------------------------ options
OptB god("god", false), neverWanted("never_wanted", false), policeIgnore("police_ignore", false), allIgnore("everyone_ignores", false), invisible("invisible", false), stamina("stamina", false), breath("breath", false), noRagdoll("no_ragdoll", false), superJump("super_jump", false), stayClean("stay_clean", false);
OptF runSpeed("run_speed", 1), jumpPower("jump_power", 10), flySpeed("fly_speed", 25);
OptB bondLock("relationship_lock", false); OptI bondTarget("relationship_value", 100);
OptB warpIn("warp_in", true), replaceLast("replace_last", true), carGod("vehicle_god", false), autoFix("auto_repair", false), carClean("vehicle_clean", false), nitrous("nitrous", false), boostKey("boost_key", false), endlessFuel("infinite_fuel", false), openCars("no_keys", false), quickEntry("instant_entry", false);
OptB unlockAll("unlock_all", false), showHidden("unlock_hidden", false);
OptB lockCash("cash_lock", false), lockBank("bank_lock", false);
OptF topSpeed("top_speed", 0), power("power", 1);
OptI pedMode("ped_mode", 0), pedCount("ped_count", 0);
OptB ammo("infinite_ammo", false), clip("infinite_clip", false), explosiveAmmo("explosive_ammo", false);
OptF timeScale("time_scale", 1), pedDensity("ped_density", 1), carDensity("car_density", 1);
OptB bulletTime("bullet_time", true), rewindOn("rewind", true), spoilers("mission_titles", false); OptF bulletScale("bullet_time_scale", 0.3f), chaosEvery("chaos_interval", 30);
std::atomic<bool> noclip{false}, freecam{false}, chaos{false}, clockFrozen{false};       // never restored at start
std::atomic<int> wantedPick{0}, hourPick{12}, weatherPick{0}; std::atomic<float> snow{0};
}  // namespace
OptB optTelemetry("telemetry", false), optMph("mph", true), optPad("controller", true), optPictures("pictures", true);
OptI optMenuKey("menu_key", 0), optSide("menu_side", 0);
OptF optScale("menu_scale", 1);

// ------------------------------------------------------------------ shared state
namespace {
std::mutex g_lock;                                               // guards everything in this block
Telemetry g_tele; sys::Balance g_money; float g_bond = -1, g_fuel = -1; int g_looks = 0, g_look = -1; std::wstring g_carName;
struct Weapon { u32 hash; std::wstring name; };
std::vector<Weapon> g_weapons;                                   // only what this build accepts
std::atomic<double> g_wantMoney{-10}, g_wantBond{-10}, g_lastTick{-10};

struct Row { std::wstring cat, model, title; };
struct Place { std::wstring cat, name; float x, y, z; };
std::vector<Row> g_vehicles, g_peds; std::vector<Place> g_places, g_saved;
std::vector<Weapon> g_allWeapons;

Ent g_ped, g_car; bool g_inCar = false; V3 g_pos;                // script thread only
std::vector<Ent> g_spawned; Ent g_lastCar; V3 g_undo; bool g_hasUndo = false; std::vector<Ent> g_guards;
std::mt19937 g_rng{std::random_device{}()};
float rnd(float a, float b) { return std::uniform_real_distribution<float>(a, b)(g_rng); }

bool exists(Ent e) { return e && call<bool>(N_EXISTS, e); }
V3 coords(Ent e) { return call<V3>(N_COORDS, e, false); }
float headingOf(Ent e) { return call<float>(N_HEADING, e); }
V3 ahead(float h) { return {-sinf(h), cosf(h), 0}; }
V3 lookDir(V3 r) { return {-sinf(r.z) * cosf(r.x), cosf(r.z) * cosf(r.x), sinf(r.x)}; }
void place(Ent e, V3 p) { p.w = 0; call(N_SET_COORDS, e, p, true, true, false, -1.f); }
Ent mover() { return g_inCar && g_car ? g_car : g_ped; }
bool gameFocused() { DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid); return pid == GetCurrentProcessId(); }
bool g_focus = false;
bool key(int vk) { return g_focus && !g_typing && (GetAsyncKeyState(vk) & 0x8000); }
struct Press { bool was = false; bool operator()(int vk) { const bool d = key(vk), hit = d && !was; was = d; return hit; } };

void report(const char* e, const std::wstring& good) { toast(e ? widen(e) : good); }
void removeEntity(Ent e) {
    if (!exists(e) || e == g_ped) return;
    if (e == g_car) call(N_SET_COORDS, g_ped, coords(e) + V3{0, 0, 1.2f}, true, true, false, -1.f);
    call(N_MISSION_ENTITY, e, true, true); alignas(16) Ent ref = e; call(N_DELETE, &ref);
}
bool ground(float x, float y, float from, float* z) {
    alignas(16) float out[4]{}, normal[4]{};
    if (!call<bool>(N_GROUND_Z, V3{x, y, from}, &out[0], &normal[0]) || !std::isfinite(out[0])) return false;
    *z = out[0]; return true;
}

// ---- teleport
bool g_moving = false;
Task teleportTask(V3 to, bool findGround, std::wstring name) {
    if (g_moving) co_return;
    g_moving = true; struct Off { ~Off() { g_moving = false; } } off;
    const Ent who = mover(); const V3 from = coords(who);
    if (!exists(who)) co_return;
    call(N_FREEZE, who, true);
    call(N_SCENE_START, V3{to.x, to.y, findGround ? 30.f : to.z}, 60.f, 0);
    bool ok = !findGround; float z = to.z; const double t0 = nowSec();
    if (findGround) {                                            // hover over the spot until its ground has streamed in
        for (int i = 0; nowSec() - t0 < 8 && !ok; ++i) {
            static const float tries[] = {60, 150, 300, 20, 500}; const float h = tries[(i / 12) % 5];
            place(who, {to.x, to.y, h});
            call(N_REQUEST_COLLISION, V3{to.x, to.y, h});
            ok = nowSec() - t0 > 0.4 && ground(to.x, to.y, h + 400, &z);
            if (!ok) co_await wait{};
        }
    }
    if (ok) {
        const V3 at{to.x, to.y, z + 1.0f};
        for (const double t1 = nowSec(); nowSec() - t1 < 4;) {
            place(who, at); call(N_REQUEST_COLLISION, at); co_await wait{0.05};
            float g; if (nowSec() - t1 > 0.5 && ground(at.x, at.y, at.z + 1, &g)) break;
        }
    } else place(who, from);
    call(N_SCENE_STOP); call(N_FREEZE, who, false); call(N_SET_VELOCITY, who, V3{});
    if (ok) { g_undo = from; g_hasUndo = true; toast(name); } else toast(L"No ground found there, so you were put back");
}
void teleport(V3 to, bool findGround, const std::wstring& name) { g_moving ? toast(L"Already teleporting") : start(teleportTask(to, findGround, name)); }

// ---- what shops will sell
std::atomic<int> g_unlocked{0};
void tickUnlocks(double t) {
    static int was = 0; const int now = (unlockAll ? kUnlocked : 0) | (showHidden ? kUnlockVisible : 0);
    if (now != was) {
        if (assumeUnlocks(u8(now))) was = now;
        else { unlockAll = false; showHidden = false; saveOptions(); toast(L"The unlocker doesn't work with this version of the game"); return; }
    }
    static double next = 0; if (!was || t < next) return; next = t + 1;
    std::string line; for (u32 id : newlyAssumed()) { char b[12]; snprintf(b, sizeof b, " %08X", id); line += b; ++g_unlocked; if (line.size() > 200) { logf("opened:%s", line.c_str()); line.clear(); } }
    if (!line.empty()) logf("opened:%s", line.c_str());
}
// ---- other people's cars
void unlockCar(Ent v) {                                          // doors, key cloning, immobilizer, hotwiring, alarm
    call(N_LOCKS, v, 1); call(N_NEEDS_KEY, v, false); call(N_IMMOBILIZER, v, false); call(N_HOTWIRE, v, false); call(N_ALARM, v, false);
}
Task keepUnlocked(Ent v) { for (double s : {0.0, 1.0, 3.0}) { if (s > 0) co_await wait{s}; if (!exists(v)) co_return; unlockCar(v); } }   // the game locks some cars a moment after they appear
void tickTheft(double t) {
    if (g_inCar || g_moving || (!openCars && !quickEntry)) return;
    static double next = 0, again = 0; static Ent done;
    if (openCars && t >= next) { next = t + 0.25; V3 p = g_pos; p.w = 0; if (const Ent v = call<Ent>(N_NEAREST_CAR, p, 8.f, u64(0), 127); exists(v)) unlockCar(v); }   // before you reach for the handle
    const Ent v = call<Ent>(N_ENTERING, g_ped, false); if (!exists(v)) return;
    if (v == done && t < again) return;
    done = v; again = t + 1; if (openCars) unlockCar(v);
    if (quickEntry && call<bool>(N_SEAT_FREE, v, -1)) { call(N_INTO_VEHICLE, g_ped, v, -1); call(N_ENGINE, v, true, true, false); }
}
float fuelOf(Ent v) {                                            // 0..1, -1 when it has no tank
    alignas(16) float cap[4]{}, now[4]{}; call(N_FUEL, v, &cap[0], &now[0]);
    return cap[0] > 0 && std::isfinite(now[0]) && now[0] >= 0 ? std::min(now[0] / cap[0], 1.f) : -1;
}
void tickFuel(double t) {
    static Ent held; static double again = 0;
    if (held && (!endlessFuel || !(held == g_car))) { if (exists(held)) call(N_MIN_FUEL, held, 0.f); held = {}; }   // the car you leave burns fuel again
    if (!endlessFuel || !g_inCar || (held && t < again)) return;
    again = t + 5; held = g_car; call(N_MIN_FUEL, g_car, 1.f);
}

// ---- money that comes back
struct Floor { i64 cash = -1, bank = -1; }; std::map<u64, Floor> g_floors; double g_cashPause = 0;   // what each character had, by model
void moneyMoved() { g_floors.erase(call<u64>(N_MODEL_OF, g_ped)); }   // set from the menu: start again from the new amount
void tickCashLock(double t) {
    if (!lockCash && !lockBank) { g_floors.clear(); return; }
    static u64 who = 0; static double since = 0; const u64 model = call<u64>(N_MODEL_OF, g_ped);
    if (model != who) { who = model; since = t; }                // just switched character: let the game settle on whose money this is
    if (t - since < 4 || t < g_cashPause || sys::missionActive()) return;
    const sys::Balance b = sys::balance(); if (b.cash < 0 || b.bank < 0) return;
    Floor& f = g_floors[model];
    if (!lockCash || b.cash > f.cash) f.cash = b.cash;           // earning raises it, spending is paid back
    if (!lockBank || b.bank > f.bank) f.bank = b.bank;
    const char* e = nullptr;
    if (b.cash < f.cash) e = sys::addCash(f.cash - b.cash);
    if (b.bank < f.bank) if (const char* n = sys::addBank(f.bank - b.bank)) e = n;
    if (e) { g_cashPause = t + 10; logf("money lock: %s", e); }
}

// ---- spawning
Task spawnCarTask(std::wstring model, std::wstring title, u64 byKey = 0, std::function<void(Ent)> then = {}) {
    const u64 k = byKey ? byKey : modelKey(narrow(model).c_str());
    if (!call<bool>(N_MODEL_VALID, k) || !call<bool>(N_IS_CAR_MODEL, k)) { toast(byKey ? L"This version of the game doesn't have that vehicle" : L"No vehicle is called \u201C" + model + L"\u201D"); co_return; }
    call(N_REQUEST_MODEL, k);
    for (const double t = nowSec(); !call<bool>(N_MODEL_LOADED, k) && nowSec() - t < 10;) co_await wait{};
    if (!exists(g_ped)) co_return;
    const float h = headingOf(mover()), speed = g_inCar ? call<float>(N_SPEED, g_car) : 0;
    const bool swap = replaceLast && g_lastCar && exists(g_lastCar);
    const bool same = swap && g_inCar && g_lastCar == g_car;
    if (swap && !same) removeEntity(g_lastCar);
    const V3 at = coords(mover()) + (warpIn && !g_inCar ? V3{0, 0, 1} : ahead(h) * 6.5f + V3{0, 0, 0.6f});
    const Ent old = same ? g_lastCar : Ent{};
    if (swap && !same) g_lastCar = {};
    sys::spawnVehicle(k, at, h, [=](Ent v, const char* e) {
        call(N_RELEASE_MODEL, k);
        if (e) return toast(L"Couldn't spawn " + title + L": " + widen(e));
        call(N_MISSION_ENTITY, v, true, true); call(N_UPRIGHT, v, true, 0, false);
        if (warpIn && exists(g_ped)) {
            call(N_INTO_VEHICLE, g_ped, v, -1); call(N_ENGINE, v, true, true, false);
            if (speed > 3) call(N_FORWARD, v, speed, false);
        }
        if (old && exists(old)) { alignas(16) Ent ref = old; call(N_MISSION_ENTITY, old, true, true); call(N_DELETE, &ref); }
        g_lastCar = v; g_spawned.push_back(v); start(shop::stripTracker(v, false)); start(keepUnlocked(v)); toast(title); if (then) then(v);
    });
}
u32 guardWeapon() {
    std::lock_guard l(g_lock); u32 any = 0;
    for (auto& w : g_weapons) { if (w.name.find(L"Carbine") != std::wstring::npos) return w.hash; if (!any && w.name.find(L"Pistol") != std::wstring::npos) any = w.hash; }
    return any;
}
Task spawnPedTask(std::wstring model, std::wstring title, int count, int mode) {
    const u64 k = modelKey(narrow(model).c_str());
    if (!call<bool>(N_MODEL_VALID, k) || !call<bool>(N_IS_PED_MODEL, k)) { toast(L"No character is called \u201C" + model + L"\u201D"); co_return; }
    call(N_REQUEST_MODEL, k);
    for (const double t = nowSec(); !call<bool>(N_MODEL_LOADED, k) && nowSec() - t < 10;) co_await wait{};
    for (int i = 0; i < count && exists(g_ped); ++i) {
        const float h = headingOf(g_ped), side = (i - (count - 1) / 2.f) * 1.4f;
        const V3 p = coords(g_ped) + ahead(h) * (mode == 2 ? 9.f : 3.f) + ahead(h - kPi / 2) * side;
        const bool last = i == count - 1;
        sys::spawnPed(k, p, h + kPi, [=](Ent e, const char* err) {
            if (last) call(N_RELEASE_MODEL, k);
            if (err) return toast(L"Couldn't spawn " + title + L": " + widen(err));
            call(N_MISSION_ENTITY, e, true, true); g_spawned.push_back(e);
            const u32 gun = mode ? guardWeapon() : 0;
            if (gun) sys::giveItem(e, gun, 200);
            if (mode == 1) { call(N_JOIN_GROUP, e, call<Ent>(N_GROUP_OF, g_ped)); call(N_PED_FLAG, e, 222, true); g_guards.push_back(e); }
            if (mode == 2) call(N_COMBAT, e, g_ped, 0, 16, 0, 0);
            if (last) toast(mode == 1 ? title + L" joined you" : mode == 2 ? title + L" is after you" : title);
        });
        co_await wait{0.15};
    }
}
Task giveAllTask(std::vector<Weapon> list) {
    int n = 0; const Ent p = g_ped;
    for (auto& w : list) { if (!exists(p)) break; n += sys::giveItem(p, w.hash, 1); co_await wait{0.03}; }
    toast(L"Gave " + std::to_wstring(n) + L" weapons");
}

// ---- set pieces
Task fireworksTask() {
    toast(L"Look up");
    for (int i = 0; i < 40 && exists(g_ped); ++i) {
        const V3 p = coords(g_ped) + V3{rnd(-45, 45), rnd(-45, 45), rnd(35, 75)};
        call(N_EXPLOSION, p, 21, 0.f, true, false, 0.f); co_await wait{rnd(0.12f, 0.4f)};
    }
}
Task airstrikeTask() {
    if (!call<bool>(N_WAYPOINT_ON)) { toast(L"Set a waypoint on the map first"); co_return; }
    const V3 w = call<V3>(N_WAYPOINT_AT); float z = 0; const V3 me = coords(g_ped);
    if (hypotf(w.x - me.x, w.y - me.y) > 400) { toast(L"That waypoint is too far away: get within 400 m"); co_return; }
    if (hypotf(w.x - me.x, w.y - me.y) < 25) { toast(L"You're standing on the target"); co_return; }
    if (!ground(w.x, w.y, 500, &z)) { toast(L"Couldn't find the ground at the waypoint"); co_return; }
    toast(L"Airstrike inbound"); co_await wait{2.5};
    const float a = rnd(0, 2 * kPi);
    for (int i = 0; i < 12; ++i) {
        const float d = (i - 5.5f) * 5; float g = z; const V3 p{w.x + cosf(a) * d + rnd(-3, 3), w.y + sinf(a) * d + rnd(-3, 3), 0};
        ground(p.x, p.y, z + 60, &g); call(N_EXPLOSION, V3{p.x, p.y, g + 0.3f}, 6, 1.f, true, false, 0.6f); co_await wait{0.16};
    }
}
void setWeather(const char* name) { call(N_WEATHER, joaat(name), true, true, false, 0.f, false, false); }

struct ChaosFx { const wchar_t* name; std::function<void()> on, off; float seconds; };
float g_fxTime = 1, g_fxRun = 1;                                 // chaos overrides, folded into the normal time/run handling
const std::vector<ChaosFx>& chaosList() {
    static const std::vector<ChaosFx> v = {
        {L"Three stars", [] { call(N_SET_WANTED, g_ped, 3); }, {}, 0},
        {L"Slow motion", [] { g_fxTime = 0.35f; }, [] { g_fxTime = 1; }, 8},
        {L"Fast feet", [] { g_fxRun = 1.8f; }, [] { g_fxRun = 1; }, 20},
        {L"Lift-off", [] { V3 s = call<V3>(N_VELOCITY, mover()); s.z += g_inCar ? 16.f : 7.f; call(N_SET_VELOCITY, mover(), s); }, {}, 0},
        {L"Thunderstorm", [] { setWeather("THUNDER"); for (int i = 0; i < 3; ++i) call(N_LIGHTNING); }, {}, 0},
        {L"Fog bank", [] { setWeather("FOG"); }, {}, 0}, {L"Snow day", [] { setWeather("SNOW"); }, {}, 0}, {L"Clear skies", [] { setWeather("SUN"); }, {}, 0},
        {L"Time skip", [] { call(N_SET_CLOCK, int(rnd(0, 23.9f)), 0, 0, false); }, {}, 0},
        {L"Fireworks", [] { start(fireworksTask()); }, {}, 0},
        {L"Surprise ride", [] { if (!g_vehicles.empty()) { const Row& r = g_vehicles[g_rng() % g_vehicles.size()]; start(spawnCarTask(r.model, r.title)); } }, {}, 0},
        {L"Full service", [] { if (g_inCar) call(N_FIX, g_car); call(N_SET_HEALTH, g_ped, call<int>(N_MAX_HEALTH, g_ped, false), Ent{}, false, false); }, {}, 0},
        {L"Hard brake", [] { if (g_inCar) call(N_FORWARD, g_car, 0.f, false); }, {}, 0},
        {L"New outfit", [] { const int n = sys::lookCount(g_ped); if (n) sys::wearLook(g_ped, int(g_rng() % n), [](const char*) {}); }, {}, 0},
    };
    return v;
}

// ---- held-key effects and continuous toggles
struct Frame { V3 pos, vel; float heading; Ent who; };
std::deque<Frame> g_history; double g_sampled = 0; bool g_rewinding = false;
int g_cam = -1; V3 g_camPos; float g_scaleNow = 1, g_runNow = 1, g_topNow = 0; Ent g_topCar; double g_slow = 0, g_second = 0;
int g_maxWanted = -1; double g_fallUntil = 0; bool g_falling = false;

V3 flyInput() {                                                  // camera-relative WASD + Space/Ctrl, Shift = fast
    const V3 r = call<V3>(N_CAM_ROT, 2), f = lookDir(r), s{cosf(r.z), sinf(r.z), 0};
    const float fw = float(key('W')) - float(key('S')), sd = float(key('D')) - float(key('A')), up = float(key(VK_SPACE)) - float(key(VK_CONTROL));
    const pad::State p = g_focus && optPad ? pad::now() : pad::State{}; const bool stick = p.lx * p.lx + p.ly * p.ly > 0.04f;   // and a pad's left stick, L3 = fast
    return (f * (fw + (stick ? p.ly : 0)) + s * (sd + (stick ? p.lx : 0)) + V3{0, 0, up}) * (flySpeed * (key(VK_SHIFT) || (p.buttons & pad::L3) ? 4.f : 1.f));
}
template <class F> void edge(bool now, bool& was, F set) { if (now) set(true); else if (was) set(false); was = now; }

void setGod(Ent e, bool on) { call(N_INVINCIBLE, e, on); call(N_CAN_DAMAGE, e, !on); }
void tickFlight(double dt) {
    static bool was = false; static Ent who;
    const bool on = noclip && !g_moving;
    if (on) {
        const Ent m = mover();
        if (was && !(who == m)) { call(N_COLLISION, who, true, true, false); call(N_FREEZE, who, false); }
        if (!was || !(who == m)) { call(N_COLLISION, m, false, false, false); call(N_FREEZE, m, true); who = m; }
        if (!freecam) { place(m, coords(m) + flyInput() * float(dt)); call(N_SET_HEADING, m, call<V3>(N_CAM_ROT, 2).z); }
    } else if (was && exists(who)) { call(N_COLLISION, who, true, true, false); call(N_FREEZE, who, false); call(N_SET_VELOCITY, who, V3{}); g_fallUntil = nowSec() + 6; }
    was = on;
}
void tickFreecam(double dt) {
    static Ent held;
    if (freecam && g_cam < 0) {
        g_cam = call<int>(N_CREATE_CAMERA, joaat("DEFAULT_SCRIPTED_CAMERA"), false);
        if (g_cam < 0 || !handler(N_CREATE_CAMERA)) { g_cam = -1; freecam = false; toast(L"The game wouldn't make a camera"); return; }
        g_camPos = call<V3>(N_CAM_COORD); held = mover(); call(N_FREEZE, held, true);
        call(N_SET_CAM_COORD, g_cam, g_camPos, false); call(N_SET_CAM_ACTIVE, g_cam, true); call(N_RENDER_CAMS, true, false, 0, true, false, 0);
    }
    if (g_cam < 0) return;
    if (freecam) {
        g_camPos = g_camPos + flyInput() * float(dt); g_camPos.w = 0;
        call(N_SET_CAM_COORD, g_cam, g_camPos, false); call(N_SET_CAM_ROT, g_cam, call<V3>(N_CAM_ROT, 2), 2, false);
    } else {
        call(N_RENDER_CAMS, false, false, 0, true, false, 0); call(N_SET_CAM_ACTIVE, g_cam, false); call(N_DESTROY_CAM, g_cam, false); g_cam = -1;
        if (exists(held) && !noclip) call(N_FREEZE, held, false);
    }
}
void tickRewind(double t) {
    const Ent m = mover(); const bool hold = rewindOn && !g_moving && !noclip && !freecam && key('U');
    if (hold) {
        if (!g_rewinding && g_history.empty()) return;
        g_rewinding = true;
        for (int i = 0; i < 2 && g_history.size() > 1; ++i) if (g_history[g_history.size() - 2].who == m) g_history.pop_back(); else break;
        const Frame& f = g_history.back();
        if (f.who == m) { place(m, f.pos); call(N_SET_HEADING, m, f.heading); call(N_SET_VELOCITY, m, V3{}); }
        return;
    }
    if (g_rewinding) { g_rewinding = false; if (!g_history.empty() && g_history.back().who == m) call(N_SET_VELOCITY, m, g_history.back().vel); }
    if (!rewindOn) { g_history.clear(); return; }
    if (t - g_sampled >= 1 / 60.0) {
        g_sampled = t; g_history.push_back({coords(m), call<V3>(N_VELOCITY, m), headingOf(m), m});
        if (g_history.size() > 1200) g_history.pop_front();
    }
}
void tickChaos(double t) {
    static double next = 0, ends = 0; static const ChaosFx* now = nullptr; static bool was = false;
    if (now && (t >= ends || !chaos)) { if (now->off) now->off(); now = nullptr; }
    if (chaos && !was) next = t + 5;
    was = chaos;
    if (!chaos || t < next || call<bool>(N_FADED_OUT) || sys::missionActive()) return;
    const auto& l = chaosList(); const ChaosFx& f = l[g_rng() % l.size()];
    if (now && now->off) now->off();
    now = nullptr; f.on(); toast(std::wstring(L"Chaos: ") + f.name);
    if (f.seconds > 0) { now = &f; ends = t + f.seconds; }
    next = t + chaosEvery;
}
void tick(double dt) {
    const double t = nowSec(); g_lastTick = t; g_focus = gameFocused(); if (optPad) pad::keepFromGame();
    const Ent ped = call<Ent>(N_PLAYER_PED);
    morph::tick(t, exists(ped) ? ped : Ent{});
    if (!exists(ped)) { shop::tick(t, {}); std::lock_guard l(g_lock); g_tele.valid = false; g_ped = {}; return; }
    static bool wGod, wInv, wRag, wPolice, wAll, wAmmo, wClip, wBoom, wBreath, wStam, wCarGod;
    if (!(ped == g_ped) && exists(g_ped)) {                      // switched character: leave the old one as the game had it
        if (wGod) setGod(g_ped, false);
        if (wInv) call(N_VISIBLE, g_ped, true);
        g_history.clear();
    }
    g_ped = ped; g_inCar = call<bool>(N_IN_VEHICLE, ped, false, false, false);
    const Ent oldCar = g_car; g_car = g_inCar ? call<Ent>(N_VEHICLE_OF, ped, false) : Ent{}; if (!g_car) g_inCar = false;
    if (oldCar && !(oldCar == g_car) && wCarGod && exists(oldCar)) { setGod(oldCar, false); wCarGod = false; }
    g_pos = coords(ped); const u8 idx = u8(call<int>(N_PLAYER_INDEX));

    // per frame
    if (pedDensity != 1) call(N_PED_DENSITY, float(pedDensity));
    if (carDensity != 1) { call(N_CAR_DENSITY, float(carDensity)); call(N_RANDOM_DENSITY, float(carDensity)); call(N_PARKED_DENSITY, float(carDensity)); }
    if (g_inCar) {
        if (power != 1) call(N_POWER, g_car, float(power));
        if (nitrous) call(N_NITROUS, g_car, 1.f);
        if (boostKey && key('B')) call(N_FORWARD, g_car, std::min(call<float>(N_SPEED, g_car) + 28.f * float(dt), 110.f), false);
    }
    record::tick(t, ped); body::tick(t, ped); { std::vector<Ent> mine = g_guards; mine.insert(mine.end(), g_spawned.begin(), g_spawned.end()); crowd::tick(t, ped, mine, crowd::mode == crowd::Riot ? guardWeapon() : 0); } tickUnlocks(t); tickTheft(t); tickFuel(t);
    items::tick(t, ped); markers::tick(t, g_pos, !g_inCar); shop::tick(t, g_car); guns::tick(t, ped); closet::tick(t, ped, unlockAll); tickFlight(dt); tickFreecam(dt); tickRewind(t); tickChaos(t);
    static Press space;
    if (space(VK_SPACE) && superJump && !g_inCar && !noclip && !freecam && !call<bool>(N_IN_AIR, ped)) {
        V3 v = call<V3>(N_VELOCITY, ped); v.x *= 1.3f; v.y *= 1.3f; v.z = jumpPower; call(N_SET_VELOCITY, ped, v); g_fallUntil = t + 12;
    }
    const bool air = g_fallUntil > t; if (air && t > g_fallUntil - 11 && !call<bool>(N_IN_AIR, ped)) g_fallUntil = std::min(g_fallUntil, t + 0.6);
    const float scale = g_moving ? 1.f : bulletTime && key('Z') ? float(bulletScale) : timeScale * g_fxTime;
    if (scale != g_scaleNow) { call(N_TIME_SCALE, scale); g_scaleNow = scale; }

    if (t - g_slow >= 0.25) {                                    // things the game may reset behind our back
        g_slow = t;
        edge(god || air, wGod, [&](bool on) { setGod(ped, on); });
        edge(invisible, wInv, [&](bool on) { call(N_VISIBLE, ped, !on); });
        edge(noRagdoll || air, wRag, [&](bool on) { call(N_RAGDOLL, ped, !on); });
        edge(policeIgnore, wPolice, [&](bool on) { call(N_POLICE_IGNORE, ped, on); });
        edge(allIgnore, wAll, [&](bool on) { call(N_ALL_IGNORE, ped, on); });
        edge(ammo, wAmmo, [&](bool on) { call(N_AMMO, ped, on); });
        edge(clip, wClip, [&](bool on) { call(N_CLIP, ped, on); });
        edge(explosiveAmmo, wBoom, [&](bool on) { call(N_EXPLOSIVE_AMMO, idx, on); });
        edge(breath, wBreath, [&](bool on) { call(N_BREATH, idx, on); });
        edge(stamina, wStam, [&](bool on) { call(N_PED_FLAG, ped, 540, on); });
        if (neverWanted) {
            if (g_maxWanted < 0) { g_maxWanted = call<int>(N_GET_MAX_WANTED); if (g_maxWanted < 1 || g_maxWanted > 10) g_maxWanted = 5; }
            call(N_SET_MAX_WANTED, 0); if (call<int>(N_GET_WANTED, ped) > 0) call(N_CLEAR_WANTED, ped);
        } else if (g_maxWanted >= 0) { call(N_SET_MAX_WANTED, g_maxWanted); g_maxWanted = -1; }
        const float run = runSpeed * g_fxRun;
        if (run != 1) call(N_MOVE_SPEED, run, true); else if (g_runNow != 1) call(N_MOVE_SPEED_RESET);
        g_runNow = run;
        if (stayClean) { call(N_CLEAR_DIRT, ped); call(N_CLEAR_WET, ped); call(N_OUTFIT_DIRT, ped, 0.f); }
        if (g_inCar) {
            edge(carGod, wCarGod, [&](bool on) { setGod(g_car, on); });
            if (carClean) call(N_CAR_DIRT, g_car, 0.f);
            if (autoFix && call<int>(N_HEALTH, g_car) < call<int>(N_MAX_HEALTH, g_car, false)) call(N_FIX, g_car);
            if (!(g_topCar == g_car)) { g_topCar = g_car; g_topNow = 0; }
            if (topSpeed != g_topNow) { call(N_TOP_SPEED, g_car, float(topSpeed)); g_topNow = topSpeed; }
        }
        for (size_t i = 0; i < g_guards.size();) if (!exists(g_guards[i]) || call<bool>(N_DEAD, g_guards[i])) g_guards.erase(g_guards.begin() + i); else ++i;
    }
    if (t - g_second >= 1) {
        g_second = t;
        if (!morph::away()) tickCashLock(t);
        if (bondLock && sys::relationship() >= 0 && std::abs(sys::relationship() - bondTarget) > 1 && !sys::missionActive()) sys::setRelationship(bondTarget);
        if (g_weapons.empty() && !g_allWeapons.empty()) {
            std::vector<Weapon> ok; for (auto& w : g_allWeapons) if (call<bool>(N_WEAPON_VALID, w.hash)) ok.push_back(w);
            if (ok.empty()) g_allWeapons.clear();
            std::lock_guard l(g_lock); g_weapons = std::move(ok);
        }
        const int looks = sys::lookCount(ped); std::lock_guard l(g_lock); if (looks != g_looks) g_look = -1; g_looks = looks;
    }
    static double pub = 0;
    if (t - pub >= 0.1) {
        pub = t; Telemetry n; n.valid = true; n.x = g_pos.x; n.y = g_pos.y; n.z = g_pos.z; n.vehicle = g_inCar;
        n.heading = headingOf(mover()); n.speed = call<float>(N_SPEED, mover()); n.hour = call<int>(N_CLOCK_H); n.minute = call<int>(N_CLOCK_M);
        n.health = call<int>(N_HEALTH, ped); n.wanted = call<int>(N_GET_WANTED, ped);
        const bool money = t - g_wantMoney < 1.5, bond = t - g_wantBond < 1.5;
        const float fuel = g_inCar && g_menuOpen ? fuelOf(g_car) : -1;
        const sys::Balance b = money ? sys::balance() : sys::Balance{}; const float r = bond ? sys::relationship() : -1;
        std::lock_guard l(g_lock); g_tele = n; g_fuel = fuel; if (money) g_money = b; if (bond) g_bond = r;
    }
}

// ------------------------------------------------------------------ menu helpers
Item toggle(std::wstring l, std::atomic<bool>& o, std::wstring h = L"") { Item i; i.kind = Kind::Toggle; i.label = l; i.on = &o; i.hint = h; return i; }
Item slider(std::wstring l, std::atomic<float>& o, float lo, float hi, float step, int dec, std::wstring unit = L"", std::wstring h = L"") { Item i; i.kind = Kind::Slider; i.label = l; i.num = &o; i.lo = lo; i.hi = hi; i.step = step; i.decimals = dec; i.unit = unit; i.hint = h; return i; }
Item choice(std::wstring l, std::atomic<int>& o, std::vector<std::wstring> v, std::wstring h = L"", std::function<void()> f = {}) { Item i; i.kind = Kind::Choice; i.label = l; i.pick = &o; i.options = v; i.hint = h; i.act = f; return i; }

std::wstring dollars(i64 v) {
    if (v < 0) return L"\u2013";
    std::wstring s = std::to_wstring(v); for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(i, L",");
    return L"$" + s;
}
i64 amountOf(const std::wstring& s) {                            // "25,000", "$25k", "1.5m"; -1 when it isn't a number
    std::wstring d; double mul = 1; for (wchar_t c : s) { if (iswdigit(c) || c == L'.') d += c; else if (c == L'k' || c == L'K') mul = 1e3; else if (c == L'm' || c == L'M') mul = 1e6; else if (c != L',' && c != L'$' && c != L' ') return -1; }
    if (d.empty()) return -1;
    const double v = wcstod(d.c_str(), nullptr) * mul; return v > 9e14 ? -1 : i64(v + 0.5);
}
Item money(std::wstring l, const char* (*f)(i64), std::wstring done, std::wstring h) {
    return input(l, [=](const std::wstring& s) { const i64 v = amountOf(s); if (v < 1) return toast(L"Type an amount, like 5000"); post([=] { const char* e = f(v); if (!e) moneyMoved(); report(e, done + dollars(v)); }); }, h);
}
Item addMoney(const char* (*f)(i64), i64 v, std::wstring where) { return action(L"Add " + dollars(v), [=] { report(f(v), L"Added " + dollars(v) + L" to " + where); }); }

template <class T> std::vector<std::pair<std::wstring, int>> cats(const std::vector<T>& v) {
    std::vector<std::pair<std::wstring, int>> o;
    for (auto& r : v) { auto it = std::find_if(o.begin(), o.end(), [&](auto& p) { return p.first == r.cat; }); if (it == o.end()) o.push_back({r.cat, 1}); else ++it->second; }
    return o;
}
Item named(Item i, std::wstring id) { i.id = id; return i; }
Item vehicleItem(const Row& r) { Item i = named(action(r.title, [r] { start(spawnCarTask(r.model, r.title)); }, r.model), L"car:" + r.model); i.picture = r.model; return i; }
std::wstring personPicture(const std::wstring& model);
Item pedItem(const Row& r) { Item i = named(action(r.title, [r] { start(spawnPedTask(r.model, r.title, pedCount + 1, pedMode)); }, r.model), L"ped:" + r.model); i.picture = personPicture(r.model); return i; }
std::wstring placeId(const Place& p) { wchar_t c[48]; swprintf_s(c, L":%.1f:%.1f", p.x, p.y); return L"place:" + p.name + c; }
Item placeItem(const Place& p) { wchar_t c[80]; swprintf_s(c, L"%.0f, %.0f", p.x, p.y); return named(action(p.name, [p] { teleport({p.x, p.y, p.z}, p.z == 0, p.name); }, p.cat.empty() ? c : p.cat + L"  " + c), placeId(p)); }
Item weaponItem(const Weapon& w) { wchar_t h[16]; swprintf_s(h, L"gun:%08X", w.hash); Item i = named(action(w.name, [w] { toast(sys::giveItem(g_ped, w.hash, 1) ? w.name : L"The game refused that one"); }), h); i.picture = guns::picture(w.hash); return i; }
template <class T, class F> Items catPages(const std::vector<T>& v, F make) {
    Items o; for (auto& [c, n] : cats(v)) { Item i = link(c, [&v, c, make] { Items p; for (auto& r : v) if (r.cat == c) p.push_back(make(r)); return p; }); const int k = n; i.value = [k] { return std::to_wstring(k); }; o.push_back(i); }
    return o;
}
void needCar(std::function<void()> f) { if (g_inCar) f(); else toast(L"Get in a vehicle first"); }

void savePlaces() {
    std::vector<Place> v; { std::lock_guard l(g_lock); v = g_saved; }
    std::ofstream f(g_data + L"\\places.txt", std::ios::trunc); for (auto& p : v) f << narrow(p.name) << '|' << p.x << '|' << p.y << '|' << p.z << '\n';
}

// ------------------------------------------------------------------ pages
// Pages one step below a section. "was": the sections their rows were in before 2.2, so old favourites and hotkeys still find them.
struct Group { const wchar_t *section, *label; wchar_t icon; Items (*page)(); const wchar_t* hint; std::vector<const wchar_t*> was; };
extern const std::vector<Group> kGroups;
Item group(const wchar_t* label) { for (auto& g : kGroups) if (!wcscmp(g.label, label)) { Item i = link(g.label, g.page, g.hint); i.icon = g.icon; return i; } return info(label, L""); }
Items policePage() {
    Items o{
        choice(L"Wanted level", wantedPick, {L"None", L"1 star", L"2 stars", L"3 stars", L"4 stars", L"5 stars", L"6 stars"}, L"Pick a level, then press Enter to apply it.", [] {
            const int n = wantedPick; if (n && neverWanted) return toast(L"Turn off Never wanted first");
            call(N_CLEAR_WANTED, g_ped); if (n) call(N_SET_WANTED, g_ped, n); toast(n ? std::to_wstring(n) + (n == 1 ? L" star" : L" stars") : L"Wanted level cleared"); }),
        toggle(L"Never wanted", neverWanted, L"Crimes stop adding stars. Turning this off restores the game's own limit."),
        toggle(L"Police ignore you", policeIgnore),
        toggle(L"Everyone ignores you", allIgnore),
    };
    for (auto& i : record::page()) o.push_back(i); return o;
}
Items movementPage() {
    return {
        slider(L"Run speed", runSpeed, 0.5f, 3, 0.1f, 1, L"\u00D7"),
        toggle(L"Super jump", superJump, L"Space launches you. Landing never hurts."),
        slider(L"Jump power", jumpPower, 4, 30, 1, 0),
        toggle(L"Noclip", noclip, L"Fly through anything, on foot or in a vehicle. WASD to move, Space and Ctrl for height, Shift for speed. On a controller: left stick, L3 for speed."),
        slider(L"Fly speed", flySpeed, 5, 150, 5, 0, L" m/s", L"Used by noclip and the free camera."),
    };
}
Items playerPage() {
    return {
        toggle(L"God mode", god, L"Nothing hurts you."),
        action(L"Heal", [] { call(N_SET_HEALTH, g_ped, call<int>(N_MAX_HEALTH, g_ped, false), Ent{}, false, false); toast(L"Healed"); }),
        group(L"Police and criminal record"),
        group(L"Movement"),
        toggle(L"Invisible", invisible),
        toggle(L"Unlimited stamina", stamina),
        toggle(L"Unlimited breath", breath),
        toggle(L"Never ragdoll", noRagdoll, L"Stay on your feet when hit or falling."),
        link(L"Body and fitness", body::fitnessPage, L"Strength, cardio and focus, for Jason and Lucia."),
        link(L"Rest", body::restPage, L"Sleep, skip time and save, wherever you are."),
        group(L"Play as someone else"),
        group(L"Items"),
    };
}
Items moneyPage() {
    g_wantMoney = nowSec(); sys::Balance b; { std::lock_guard l(g_lock); b = g_money; }
    return {
        info(L"Wallet", dollars(b.cash), L"The wallet holds $20,000 at most. Put larger amounts in the bank."), info(L"Bank", dollars(b.bank)),
        money(L"Set wallet to\u2026", sys::setCash, L"Wallet set to ", L"Type any amount from 1 to 20,000. 5k works too."),
        money(L"Add to wallet\u2026", sys::addCash, L"Added to wallet: ", L"Type an amount."),
        addMoney(sys::addCash, 1000, L"your wallet"), addMoney(sys::addCash, 5000, L"your wallet"), addMoney(sys::addCash, 10000, L"your wallet"),
        money(L"Add to bank\u2026", sys::addBank, L"Added to bank: ", L"Type an amount. 250k and 1.5m work too. The bank can only go up."),
        addMoney(sys::addBank, 50000, L"the bank"), addMoney(sys::addBank, 250000, L"the bank"), addMoney(sys::addBank, 1000000, L"the bank"),
        toggle(L"Keep wallet topped up", lockCash, L"What you spend comes back, and what you earn still counts. Waits while a mission is running."), toggle(L"Keep bank topped up", lockBank, L"The same, for the bank."),
    };
}
Items bondPage() {
    g_wantBond = nowSec(); float r; { std::lock_guard l(g_lock); r = g_bond; }
    Items o{info(L"Jason and Lucia", r < 0 ? L"\u2013" : std::to_wstring(int(r + 0.5f)) + L" / 100", L"How close the two of them are right now.")};
    for (auto [n, v] : {std::pair{L"Inseparable", 100}, {L"Close", 80}, {L"Steady", 50}, {L"Distant", 20}, {L"Broken", 0}}) {
        Item i = action(n, [v] { if (bondLock) bondTarget = v; report(sys::setRelationship(v), L"Relationship set to " + std::to_wstring(v)); }); i.value = [v] { return std::to_wstring(v); }; o.push_back(i);
    }
    o.push_back(input(L"Set exactly\u2026", [](const std::wstring& s) { const i64 v = amountOf(s); if (v < 0 || v > 100) return toast(L"Type a number from 0 to 100"); if (bondLock) bondTarget = int(v); post([v] { report(sys::setRelationship(int(v)), L"Relationship set to " + std::to_wstring(v)); }); }, L"0 to 100."));
    Item lock = toggle(L"Keep it there", bondLock, L"Holds the last value you picked, so story choices don't change it."); lock.local = [r] { if (bondLock && r >= 0) bondTarget = int(r + 0.5f); };
    o.push_back(lock); return o;
}
void wear(int i) { sys::wearLook(g_ped, i, [i](const char* e) { if (!e) { std::lock_guard l(g_lock); g_look = i; } report(e, L"Outfit " + std::to_wstring(i + 1)); }); }
Items clothesPage() {
    int n, now; { std::lock_guard l(g_lock); n = g_looks; now = g_look; }
    Items o{link(L"Saved outfits", closet::outfitPage, L"Keep a whole look, hair and tattoos included, and put it back on with one press."), link(L"Put something on", closet::wearPage, L"Any clothes, hair, tattoos or makeup, right away. You don't have to own them."), link(L"Own more clothes", closet::page, L"Every T-shirt, shoe and tattoo in this character's wardrobe, as if you had bought it."),
        action(L"Next outfit", [] { const int c = sys::lookCount(g_ped); int i; { std::lock_guard l(g_lock); i = g_look; } if (c) wear((i + 1) % c); else toast(L"This character has no other outfits"); }),
        action(L"Random outfit", [] { const int c = sys::lookCount(g_ped); if (c) wear(int(g_rng() % c)); else toast(L"This character has no other outfits"); }),
        action(L"Clean and dry clothes", [] { call(N_CLEAR_DIRT, g_ped); call(N_CLEAR_WET, g_ped); call(N_OUTFIT_DIRT, g_ped, 0.f); toast(L"Good as new"); }),
        toggle(L"Always clean", stayClean), action(L"Roll in the mud", [] { call(N_OUTFIT_DIRT, g_ped, 1.f); toast(L"Filthy"); })};
    if (!n) o.push_back(info(L"No outfits listed yet", L"", L"They appear here once you're in the game as Jason or Lucia."));
    for (int i = 0; i < n; ++i) { Item w = action(L"Outfit " + std::to_wstring(i + 1), [i] { wear(i); }, L"One of this character's own complete looks."); if (i == now) w.value = [] { return std::wstring(L"Wearing"); }; o.push_back(w); }
    return o;
}
Item fuelItem() {
    float f; { std::lock_guard l(g_lock); f = g_fuel; } Item i = action(L"Refuel", [] { needCar([] { if (fuelOf(g_car) < 0) return toast(L"This one has no tank"); call(N_SET_FUEL, g_car, 1.f); toast(L"Full tank"); }); });
    if (f >= 0) i.value = [f] { return std::to_wstring(int(f * 100 + 0.5f)) + L"%"; }; return i;
}
Items spawningPage() {
    return {
        input(L"Spawn by model name\u2026", [](const std::wstring& s) { post([s] { start(spawnCarTask(s, s)); }); }, L"For example: buffalo"),
        toggle(L"Get in after spawning", warpIn),
        toggle(L"Replace the last one", replaceLast, L"Removes the vehicle you spawned before."),
    };
}
Items carePage() {
    return {
        toggle(L"Repair automatically", autoFix),
        toggle(L"Indestructible", carGod),
        action(L"Clean", [] { needCar([] { call(N_CAR_DIRT, g_car, 0.f); toast(L"Clean"); }); }),
        toggle(L"Always clean", carClean),
        action(L"Turn upright", [] { needCar([] { call(N_UPRIGHT, g_car, true, 0, false); }); }),
    };
}
Items keysPage() {
    return {
        toggle(L"No keys needed", openCars, L"Any car opens and starts: no broken windows, key cloning, hotwiring or alarm. Vehicles you spawn always do."),
        toggle(L"Instant entry", quickEntry, L"Reach for a door and you're in the driver's seat. Works when nobody is sitting there."),
        action(L"Unlock this vehicle", [] { needCar([] { unlockCar(g_car); toast(L"No key needed"); }); }, L"For one that's asking for a key."),
        action(L"Remove tracker", [] { needCar([] { start(shop::stripTracker(g_car, true)); }); }, L"Vehicles you spawn never have one. This is for any other you're driving."),
        fuelItem(),
        toggle(L"Infinite fuel", endlessFuel, L"The tank of whatever you're driving stays full."),
    };
}
Items powerPage() {
    return {
        slider(L"Engine power", power, 1, 10, 0.5f, 1, L"\u00D7"),
        slider(L"Extra top speed", topSpeed, 0, 200, 10, 0, L"%"),
        toggle(L"Endless nitrous", nitrous, L"Works in vehicles that have nitrous."),
        toggle(L"Boost key", boostKey, L"Hold B to accelerate hard."),
    };
}
Items autopilotPage() {
    return {
        action(L"Drive me to the waypoint", [] { needCar([] { if (!call<bool>(N_WAYPOINT_ON)) return toast(L"Set a waypoint on the map first"); V3 w = call<V3>(N_WAYPOINT_AT); float z; if (ground(w.x, w.y, 500, &z)) w.z = z; call(N_DRIVE_TO, g_ped, g_car, w, 28.f, 1, 0, 786603, 8.f, -1.f); toast(L"Sit back"); }); }),
        action(L"Cruise around", [] { needCar([] { call(N_WANDER, g_ped, g_car, 16.f, 786603, 0); toast(L"Enjoying the view"); }); }),
        action(L"Take the wheel back", [] { call(N_CLEAR_TASKS, g_ped); }, L"Stops the autopilot."),
    };
}
Items vehiclePage() {
    return {
        link(L"Spawn a vehicle", [] { return catPages(g_vehicles, vehicleItem); }, L"Every vehicle, by type. Tab searches all of them."),
        link(L"Garage", [] { return shop::garagePage([](u64 k, std::wstring n, std::function<void(Ent)> f) { start(spawnCarTask(L"", n, k, std::move(f))); }); }, L"Save a vehicle with everything on it, and bring it back whenever you like."),
        link(L"Mod shop", shop::page, L"Paint, body, rims, performance and everything else, right where you are."),
        group(L"Spawning options"),
        action(L"Repair", [] { needCar([] { call(N_FIX, g_car); toast(L"Repaired"); }); }),
        group(L"Repairs and protection"),
        group(L"Keys and fuel"),
        group(L"Power and speed"),
        group(L"Autopilot"),
        action(L"Blow it up", [] { needCar([] { call(N_EXPLODE_CAR, g_car, 0, true, Ent{}); }); }),
        action(L"Delete it", [] { needCar([] { removeEntity(g_car); toast(L"Vehicle removed"); }); }),
    };
}
Items peoplePage() {
    return {
        link(L"Spawn someone", [] { return catPages(g_peds, pedItem); }, L"Every character model, by group. Tab searches all of them."),
        input(L"Spawn by model name\u2026", [](const std::wstring& s) { post([s] { start(spawnPedTask(s, s, pedCount + 1, pedMode)); }); }),
        choice(L"They will", pedMode, {L"Mind their business", L"Guard you", L"Attack you"}),
        choice(L"How many", pedCount, {L"1", L"2", L"3", L"4", L"5"}),
        choice(L"People around you", crowd::mode, crowd::names(), L"Everyone on foot nearby does this. Not your bodyguards or people you spawned, and not during missions."),
        action(L"Dismiss bodyguards", [] { const size_t n = g_guards.size(); for (Ent e : g_guards) removeEntity(e); g_guards.clear(); toast(n ? L"Dismissed" : L"You have no bodyguards"); }),
        action(L"Remove everything I spawned", [] { for (Ent e : g_spawned) if (!(e == g_car)) removeEntity(e); g_spawned.clear(); g_guards.clear(); if (g_inCar) g_spawned.push_back(g_car); toast(L"Cleaned up"); }, L"People and vehicles, except the one you're in."),
    };
}
Items weaponPage() {
    std::vector<Weapon> w; { std::lock_guard l(g_lock); w = g_weapons; }
    Items o{link(L"Gun workshop", guns::workshopPage, L"Attachments, camo and colours for the guns you carry."), link(L"Saved loadouts", guns::loadoutPage, L"Keep everything you carry, parts included, and take it out again with one press."), action(L"Give everything", [w] { start(giveAllTask(w)); }), toggle(L"Unlimited ammo", ammo), toggle(L"Never reload", clip), toggle(L"Explosive rounds", explosiveAmmo)};
    if (w.empty()) o.push_back(info(L"No weapons listed yet", L"", L"The list fills in once you're in the game."));
    for (auto& x : w) o.push_back(weaponItem(x)); return o;
}
const std::vector<std::pair<const wchar_t*, const char*>> kWeather = {{L"Sunny", "SUN"}, {L"Rain", "RAIN"}, {L"Thunder", "THUNDER"}, {L"Fog", "FOG"}, {L"Wind", "WIND"}, {L"Hail", "HAIL"}, {L"Snow", "SNOW"}};
Items skyPage() {
    std::vector<std::wstring> hours, sky; for (int h = 0; h < 24; ++h) { wchar_t b[8]; swprintf_s(b, L"%02d:00", h); hours.push_back(b); } for (auto& w : kWeather) sky.push_back(w.first);
    Item frz = toggle(L"Freeze the clock", clockFrozen); frz.act = [] { call(N_PAUSE_CLOCK, bool(clockFrozen)); };
    Item sn = slider(L"Snow on the ground", snow, 0, 1, 0.1f, 1); sn.act = [] { call(N_SNOW, float(snow)); };
    return {
        choice(L"Time", hourPick, hours, L"Pick an hour, then press Enter to apply it.", [] { call(N_SET_CLOCK, int(hourPick), 0, 0, false); }),
        frz,
        choice(L"Weather", weatherPick, sky, L"Pick the weather, then press Enter to apply it. It stays until you release it.", [] { setWeather(kWeather[weatherPick].second); toast(kWeather[weatherPick].first); }),
        action(L"Release the weather", [] { call(N_CLEAR_OVERRIDE); call(N_CLEAR_PERSIST); call(N_RANDOM_WEATHER); toast(L"The game controls the weather again"); }),
        sn,
    };
}
Items worldPage() {
    return {
        group(L"Time and weather"),
        group(L"People"),
        slider(L"People on the streets", pedDensity, 0, 3, 0.25f, 2, L"\u00D7"),
        slider(L"Traffic", carDensity, 0, 3, 0.25f, 2, L"\u00D7"),
        action(L"Clear the area", [] { V3 p = g_pos; p.w = 0; call(N_CLEAR_AREA, p, 100.f, u64(0)); toast(L"Cleared"); }, L"Removes ambient people, vehicles and debris within 100 m."),
        group(L"Camera and slow motion"),
        group(L"Chaos and fun"),
    };
}
Items teleportPage() {
    Items o{
        action(L"Go to the waypoint", [] { if (!call<bool>(N_WAYPOINT_ON)) return toast(L"Set a waypoint on the map first"); const V3 w = call<V3>(N_WAYPOINT_AT); teleport({w.x, w.y, 0}, true, L"Waypoint"); }),
        action(L"Go back", [] { if (g_hasUndo) teleport(g_undo, false, L"Back where you were"); else toast(L"Nothing to go back to"); }, L"Returns you to where you were before the last teleport."),
        group(L"Collectables on the map"),
        link(L"Places", [] { return catPages(g_places, placeItem); }, L"Map locations by type. Data: gtadb.org, CC BY 4.0."),
        link(L"Saved places", [] {
            std::vector<Place> s; { std::lock_guard l(g_lock); s = g_saved; } Items p;
            for (auto& x : s) p.push_back(link(x.name, [x] { Item del = action(L"Delete", {}); del.confirm = true; del.local = [x] { { std::lock_guard l(g_lock); std::erase_if(g_saved, [&](const Place& q) { return q.name == x.name && q.x == x.x; }); } savePlaces(); toast(L"Deleted " + x.name); };
                Item go = placeItem(x); go.label = L"Go there"; return Items{go, del}; }));
            if (p.empty()) p.push_back(info(L"Nothing saved yet", L"", L"Use \u201CSave this spot\u201D on the previous page.")); return p; }),
        input(L"Save this spot\u2026", [](const std::wstring& s) { if (s.empty()) return; std::wstring n = s; std::replace(n.begin(), n.end(), L'|', L'/'); const Telemetry t = telemetry(); if (!t.valid) return toast(L"You need to be in the game for that"); { std::lock_guard l(g_lock); g_saved.push_back({L"", n, t.x, t.y, t.z}); } savePlaces(); toast(L"Saved " + n); }, L"Type a name for it."),
        input(L"Go to coordinates\u2026", [](const std::wstring& s) { std::wstring c = s; std::replace(c.begin(), c.end(), L',', L' '); std::wistringstream in(c); float x, y, z = 0; if (!(in >> x >> y)) return toast(L"Type them as x, y or x, y, z"); const bool hasZ = bool(in >> z); post([=] { teleport({x, y, hasZ ? z : 0}, !hasZ, L"Arrived"); }); }, L"x, y or x, y, z")};
    return o;
}
std::wstring missionName(const sys::Mission& m, int number) { return spoilers ? widen(m.title) : L"Mission " + std::to_wstring(number); }
Items chapterPage(int ch) {
    Items o; int k = 0;
    for (int i = 0; i < sys::kMissionCount; ++i) if (sys::kMissions[i].chapter == ch) {
        const auto& m = sys::kMissions[i]; Item it = action(missionName(m, ++k), [n = m.node] { sys::jumpToMission(n); }, L"Moves the whole story to this mission. Back up your save first."); it.confirm = true; o.push_back(it);
    }
    return o;
}
Items missionPage() {
    Items o{info(L"Status", widen(sys::storyStatus()), L"Stand in free roam. The game doesn't let anything leave a mission that's already running."),
            action(L"Find available missions", [] { sys::refreshStory(); }, L"Asks the story which missions are open right now.")};
    for (u32 n : sys::activeNodes()) if (const auto* m = sys::findMission(n)) {
        int k = 0; for (const auto* q = sys::kMissions; q <= m; ++q) k += q->chapter == m->chapter;
        Item i = action(L"Skip: " + (spoilers ? missionName(*m, k) : L"chapter " + std::to_wstring(m->chapter) + L", mission " + std::to_wstring(k)), [n] { sys::passNode(n); }, L"Marks this open mission as passed without playing it. Back up your save first."); i.confirm = true; o.push_back(i);
    }
    for (int c = 1; c <= 5; ++c) o.push_back(link(L"Jump to chapter " + std::to_wstring(c), [c] { return chapterPage(c); }, L"Skips the story ahead, or back, to a mission in this chapter."));
    o.push_back(toggle(L"Show mission titles", spoilers, L"Spoilers.")); return o;
}
Items unlockPage() {
    Item count = info(L"Opened so far", L"", L"How many locked things shops and menus have asked about since the game started. The log lists them.");
    count.value = [] { return std::to_wstring(int(g_unlocked)); };
    Item still = link(L"What's still locked", locked::page, L"Everything your save hasn't unlocked yet, by kind."); still.value = locked::summary;
    return {
        toggle(L"Unlock everything", unlockAll, L"Shops sell what normally needs races or missions first. You still pay. Also puts the collectable watches of whoever you're playing in their wardrobe, and those stay in your save."),
        toggle(L"Show hidden items too", showHidden, L"Only for things a shop doesn't list at all. Some may be unfinished and not work."),
        count,
        still,
    };
}
Items storyPage() {
    return {
        group(L"Money"),
        group(L"Relationship"),
        group(L"Missions"),
        group(L"Unlocks"),
    };
}
Items cameraPage() {
    return {
        toggle(L"Free camera", freecam, L"Leaves your body behind. Same controls as noclip."),
        action(L"Teleport to the camera", [] { if (g_cam < 0) return toast(L"Turn on the free camera first"); const V3 p = g_camPos; freecam = false; tickFreecam(0); g_undo = coords(mover()); g_hasUndo = true; g_fallUntil = nowSec() + 12; place(mover(), p); }),
        toggle(L"Bullet time", bulletTime, L"Hold Z to slow everything down."),
        slider(L"Bullet time speed", bulletScale, 0.05f, 0.8f, 0.05f, 2, L"\u00D7"),
        slider(L"Game speed", timeScale, 0.1f, 1, 0.1f, 1, L"\u00D7"),
        toggle(L"Rewind", rewindOn, L"Hold U to run your last 20 seconds backwards, on foot or in a vehicle. Let go to carry on from there."),
    };
}
Items funPage() {
    return {
        toggle(L"Chaos mode", chaos, L"Something unplanned happens every so often. It waits while a mission is running."),
        slider(L"Chaos every", chaosEvery, 10, 120, 5, 0, L" s"),
        action(L"Fireworks", [] { start(fireworksTask()); }),
        action(L"Airstrike on the waypoint", [] { start(airstrikeTask()); }, L"Works within 400 m of you."),
        action(L"Lightning strike", [] { call(N_LIGHTNING); }),
    };
}
void allOff() {
    for (std::atomic<bool>* b : std::initializer_list<std::atomic<bool>*>{&markers::on, &unlockAll, &showHidden, &god, &neverWanted, &policeIgnore, &allIgnore, &invisible, &stamina, &breath, &noRagdoll, &superJump, &stayClean, &bondLock, &carGod, &autoFix, &carClean, &nitrous, &boostKey, &endlessFuel, &openCars, &quickEntry, &lockCash, &lockBank, &ammo, &clip, &explosiveAmmo, &noclip, &freecam, &chaos}) *b = false;
    runSpeed = 1.f; topSpeed = 0.f; power = 1.f; timeScale = 1.f; pedDensity = 1.f; carDensity = 1.f;
    record::locksOff(); crowd::mode = crowd::Off; if (morph::away()) post(morph::goBack);
    if (clockFrozen) { clockFrozen = false; post([] { call(N_PAUSE_CLOCK, false); }); }
    saveOptions(); toast(L"Everything is off");
}
Items favouritePage() {
    Items o; for (auto& s : shortcuts::favourites()) { Item i; if (!findItem(s.id, i)) { i = info(s.name, L"Not available", L"It isn't there right now. Press F4 to remove it."); i.icon = 0xE734; } i.id = s.id; if (!i.value && (i.kind == Kind::Action || i.kind == Kind::Link)) i.value = [w = shortcuts::where(s.id)] { return w; }; o.push_back(i); }
    if (o.empty()) o.push_back(info(L"No favourites yet", L"", L"Select anything in the menu and press F4 to keep it here or give it a hotkey."));
    return o;
}
Items hotkeyPage() {
    Items o; for (auto& s : shortcuts::hotkeys()) { Item i = link(s.name, [s] { return shortcuts::options(s.id, s.name, true); }, shortcuts::where(s.id)); i.value = [k = shortcuts::keyName(s.key)] { return k; }; i.icon = 0xE765; o.push_back(i); }
    if (o.empty()) o.push_back(info(L"No hotkeys yet", L"", L"Select anything in the menu and press F4 to give it a key."));
    return o;
}
Items settingsPage() {
    Item off = action(L"Turn everything off", {}); off.local = allOff;
    Item theme = group(L"Theme"); theme.value = theme::name;
    const State s = game::state; const bool live = nowSec() - g_lastTick < 2;
    return {
        choice(L"Open the menu with", optMenuKey, {L"F3 or Insert", L"F3", L"Insert", L"F11"}), toggle(L"Controller", optPad, L"D-pad left + R1 (RB on Xbox pads) opens and closes the menu."), choice(L"Menu position", optSide, {L"Left", L"Right"}), toggle(L"Pictures", optPictures, L"The game's own picture of the vehicle, weapon or animal you're on, beside the menu."),
        theme,
        slider(L"Menu size", optScale, 0.7f, 1.5f, 0.05f, 2, L"\u00D7"), toggle(L"Speed in mph", optMph), toggle(L"Telemetry", optTelemetry, L"A small readout of speed, heading, position and time."), off,
        link(L"Hotkeys", hotkeyPage, L"Every key you've set. To set one, select anything in the menu and press F4."),
        link(L"Plugins", [] { Items p; Item r = action(L"Load new plugins", {}, L"Put .asi files in the DiVIne\\plugins folder. Plugins written for ViceHook still need ViceHook."); r.local = rescanPlugins; p.push_back(r); for (auto& n : loadedPlugins()) p.push_back(info(n, L"Loaded")); return p; }),
        info(L"Game", live ? L"Connected" : s == State::Waiting ? L"Waiting" : s == State::Unsupported ? L"Unsupported version" : s == State::HookFailed ? L"Couldn't connect" : L"Not in play", L"Made for version 1.0.2.1."),
        info(L"Version", L"2.3", L"Built on research from Kerosene and VISE. See the licenses folder."),
    };
}
std::vector<std::vector<std::wstring>> table(int res) {
    std::vector<std::vector<std::wstring>> o; std::istringstream in(resourceText(res));
    for (std::string l; std::getline(in, l);) { while (!l.empty() && (l.back() == '\r')) l.pop_back(); if (l.empty()) continue; std::vector<std::wstring> c; std::istringstream r(l); for (std::string f; std::getline(r, f, '|');) c.push_back(widen(f)); o.push_back(c); }
    return o;
}
const std::vector<Group> kGroups = {
    {L"Player", L"Police and criminal record", 0xE8A5, policePage, L"Wanted stars, searches, witnesses and the Criminal Profile.", {L"Player", L"Criminal record"}},
    {L"Player", L"Movement", 0xE805, movementPage, L"Running, jumping and flying.", {L"Player"}},
    {L"Player", L"Play as someone else", 0xE748, morph::page, L"Be any person or animal, and switch back whenever you like.", {}},
    {L"Player", L"Items", 0xE719, items::page, L"Any card, collectable, magazine, snack or tool, straight into your pockets.", {}},
    {L"Vehicles", L"Spawning options", 0xE710, spawningPage, L"What happens when you spawn one, and spawning by model name.", {L"Vehicles"}},
    {L"Vehicles", L"Repairs and protection", 0xE90F, carePage, L"Keep it whole and clean.", {L"Vehicles"}},
    {L"Vehicles", L"Keys and fuel", 0xE8D7, keysPage, L"Open anything, lose the tracker, fill the tank.", {L"Vehicles"}},
    {L"Vehicles", L"Power and speed", 0xEC4A, powerPage, L"", {L"Vehicles"}},
    {L"Vehicles", L"Autopilot", 0xE707, autopilotPage, L"Let it drive you.", {L"Vehicles"}},
    {L"World", L"Time and weather", 0xE706, skyPage, L"", {L"World"}},
    {L"World", L"People", 0xE716, peoplePage, L"Spawn people, bodyguards and animals, or tell everyone nearby what to do.", {L"People"}},
    {L"World", L"Camera and slow motion", 0xE722, cameraPage, L"Free camera, bullet time, game speed and rewind.", {L"Extras", L"World"}},
    {L"World", L"Chaos and fun", 0xE8B1, funPage, L"Chaos mode, fireworks, airstrikes and lightning.", {L"Extras", L"World"}},
    {L"Teleport", L"Collectables on the map", 0xE81D, markers::page, L"Shows the cards, meteorites, watches and other things you haven't found yet.", {}},
    {L"Settings", L"Theme", 0xE790, theme::page, L"Change the menu's colours, or make your own.", {}},
    {L"Story", L"Money", 0xE8C7, moneyPage, L"Your wallet and the bank.", {L"Money"}},
    {L"Story", L"Relationship", 0xEB51, bondPage, L"How close Jason and Lucia are.", {L"Relationship"}},
    {L"Story", L"Missions", 0xE7C1, missionPage, L"Skip a mission or jump to any chapter.", {L"Missions"}},
    {L"Story", L"Unlocks", 0xE785, unlockPage, L"Open what's locked, collectable watches included.", {L"Extras"}},
};
std::wstring moved(const std::wstring& id) {                     // "Money > Add $1,000" is now "Story > Money > Add $1,000"; empty when it isn't anywhere else
    const auto path = shortcuts::split(id); if (path.size() < 2) return L""; const std::wstring rest = id.substr(path[0].size());
    for (auto& g : kGroups) for (auto* w : g.was) if (path[0] == w) for (auto& i : g.page()) if (i.label == path[1] && i.kind != Kind::Info) return std::wstring(g.section) + shortcuts::kSep + g.label + rest;
    return path[0] == L"Extras" ? L"Settings" + rest : L"";
}
Item backItem() { return named(action(L"Back to yourself", morph::goBack), L"play:back"); }
std::wstring personPicture(const std::wstring& model) { const u64 k = picture_keys::lookup(picture_keys::animals, modelKey(narrow(model).c_str())); if (!k) return L""; wchar_t b[24]; swprintf_s(b, L"key:%016llX", k); return b; }
}  // namespace

Telemetry telemetry() { std::lock_guard l(g_lock); return g_tele; }
const std::vector<Section>& sections() {
    static const std::vector<Section> s = {{L"Favourites", favouritePage}, {L"Player", playerPage}, {L"Wardrobe", clothesPage}, {L"Vehicles", vehiclePage}, {L"Weapons", weaponPage}, {L"World", worldPage}, {L"Teleport", teleportPage}, {L"Story", storyPage}, {L"Settings", settingsPage}};
    return s;
}
static bool findPath(const std::vector<std::wstring>& path, Item& out) {   // "Vehicles > Mod shop > Paint"
    if (path.size() < 2) return false;
    for (auto& s : sections()) if (s.title == path[0]) {
        Items p = s.build();
        for (size_t k = 1; k < path.size(); ++k) {
            const auto it = std::find_if(p.begin(), p.end(), [&](const Item& i) { return i.label == path[k] && i.kind != Kind::Info; }); if (it == p.end()) return false;
            if (k + 1 == path.size()) { out = *it; return true; }
            if (!it->page) return false;
            Items next = it->page(); p = std::move(next);
        }
    }
    return false;
}
bool findItem(const std::wstring& id, Item& out) {                // menu thread
    if (id == L"play:back") { out = backItem(); return true; }
    auto from = [&](auto& list, auto make) { for (auto& r : list) { Item i = make(r); if (i.id == id) { out = std::move(i); return true; } } return false; };
    auto starts = [&](const wchar_t* p) { return !id.compare(0, wcslen(p), p); };
    if (starts(L"car:")) { for (auto& r : g_vehicles) if (!id.compare(4, std::wstring::npos, r.model)) { out = vehicleItem(r); return true; } return false; }
    if (starts(L"ped:")) { for (auto& r : g_peds) if (!id.compare(4, std::wstring::npos, r.model)) { out = pedItem(r); return true; } return false; }
    if (starts(L"gun:")) { std::vector<Weapon> w; { std::lock_guard l(g_lock); w = g_weapons; } return from(w, weaponItem); }
    if (starts(L"item:")) return items::row(id, out);
    if (starts(L"place:")) { auto named = [&](const std::vector<Place>& v) { for (auto& p : v) if (!id.compare(6, p.name.size(), p.name) && id == placeId(p)) { out = placeItem(p); return true; } return false; }; std::vector<Place> s; { std::lock_guard l(g_lock); s = g_saved; } return named(g_places) || named(s); }
    if (findPath(shortcuts::split(id), out)) return true;
    const std::wstring now = moved(id); return !now.empty() && findPath(shortcuts::split(now), out);
}
Items searchAll(const std::wstring& q) {
    auto low = [](std::wstring s) { for (auto& c : s) c = towlower(c); return s; };
    std::vector<std::wstring> words; { std::wistringstream in(low(q)); for (std::wstring w; in >> w;) words.push_back(w); }
    Items best, rest; if (words.empty()) return best;
    auto add = [&](const std::wstring& name, const std::wstring& more, const std::wstring& where, auto make) {
        if (best.size() + rest.size() >= 80) return;
        const std::wstring n = low(name), all = n + L' ' + low(more) + L' ' + low(where); for (auto& w : words) if (all.find(w) == std::wstring::npos) return;
        Item i = make(); if (!i.value && (i.kind == Kind::Action || i.kind == Kind::Link)) i.value = [where] { return where; };
        (n.rfind(words[0], 0) == 0 ? best : rest).push_back(std::move(i));
    };
    auto page = [&](const Items& rows, const std::wstring& id, const std::wstring& where) { for (auto& i : rows) if (i.kind != Kind::Info) add(i.label, L"", where, [&] { Item c = i; if (c.id.empty()) c.id = id + shortcuts::kSep + i.label; return c; }); };
    for (auto& s : sections()) if (&s != &sections()[0]) { page(s.build(), s.title, s.title); for (auto& g : kGroups) if (s.title == g.section) page(g.page(), s.title + shortcuts::kSep + g.label, g.label); }   // favourites are all somewhere else too
    for (auto& r : g_vehicles) add(r.title, r.model, L"Vehicle", [&] { return vehicleItem(r); });
    { std::vector<Weapon> w; { std::lock_guard l(g_lock); w = g_weapons; } for (auto& x : w) add(x.name, L"", L"Weapon", [&] { return weaponItem(x); }); }
    items::each([&](const std::wstring& name, const std::wstring& more, std::function<Item()> make) { add(name, more, L"Item", make); });
    for (auto& p : g_places) add(p.name, p.cat, L"Place", [&] { return placeItem(p); });
    for (auto& r : g_peds) add(r.title, r.model, L"Person", [&] { return pedItem(r); });
    best.insert(best.end(), rest.begin(), rest.end()); return best;
}
void initFeatures() {
    for (auto& c : table(101)) if (c.size() >= 3) g_vehicles.push_back({c[0], c[1], c[2]});
    for (auto& c : table(102)) if (c.size() >= 3) g_peds.push_back({c[0], c[1], c[2]});
    for (auto& c : table(103)) if (c.size() >= 2) g_allWeapons.push_back({u32(wcstoul(c[0].c_str(), nullptr, 16)), c[1]});
    for (auto& c : table(104)) if (c.size() >= 5) g_places.push_back({c[0], c[1], wcstof(c[2].c_str(), nullptr), wcstof(c[3].c_str(), nullptr), wcstof(c[4].c_str(), nullptr)});
    std::ifstream f(g_data + L"\\places.txt");
    for (std::string l; std::getline(f, l);) { std::istringstream r(l); std::string n, x, y, z; if (std::getline(r, n, '|') && std::getline(r, x, '|') && std::getline(r, y, '|') && std::getline(r, z)) g_saved.push_back({L"", widen(n), float(atof(x.c_str())), float(atof(y.c_str())), float(atof(z.c_str()))}); }
    shortcuts::load();
    for (auto& l : {shortcuts::favourites(), shortcuts::hotkeys()}) for (auto& e : l) if (e.id.find(shortcuts::kSep) != std::wstring::npos) { Item i; if (!findPath(shortcuts::split(e.id), i)) if (const std::wstring now = moved(e.id); !now.empty()) shortcuts::rename(e.id, now); }   // kept from before 2.2
    if (pedCount < 0 || pedCount > 4) pedCount = 0;
    if (pedMode < 0 || pedMode > 2) pedMode = 0;
    { std::vector<std::pair<u64, std::wstring>> t; for (auto& v : g_vehicles) t.push_back({modelKey(narrow(v.model).c_str()), v.title}); shop::init(std::move(t)); t.clear(); for (auto& v : g_vehicles) t.push_back({modelKey(narrow(v.model).c_str()), v.model}); pics::init(std::move(t)); }
    { std::vector<std::pair<u32, std::wstring>> w; for (auto& x : g_allWeapons) w.push_back({x.hash, x.name}); guns::init(w); }
    theme::init(); items::init(); markers::init([](float x, float y, std::wstring name) { teleport({x, y, 0}, true, std::move(name)); });
    locked::init(); closet::init(); { std::vector<morph::Model> m; for (auto& p : g_peds) m.push_back({p.cat, p.model, p.title}); morph::init(std::move(m), personPicture); } onTick(tick);
    logf("catalogue: %zu vehicles, %zu people, %zu weapons, %zu places", g_vehicles.size(), g_peds.size(), g_allWeapons.size(), g_places.size());
}
