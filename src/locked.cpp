// Only reads. Layouts are for GTA VI 1.0.2.1:
//   unlock list  {+0 slots (a power of two), +4 used, +8 -> {u32 id, -, u8* flags}}
//   item table   {u32 id, ...}, 0x90 bytes each, sorted       unlock groups  {u32 id, +0x0C count, +0x10 -> u32 members}, 0x40 bytes each, sorted
// An unlock can carry another number than the one an item is known by. Rather than trust one field for that, every field is tried
// and only one that keeps connecting locked things to known names counts.
#include "locked.h"
#include "game.h"
#include "modshop.h"
#include "paths.h"
#include <algorithm>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>
#include <unordered_map>
#include <unordered_set>
using namespace game;

namespace {
constexpr u32 kList = 0x0A922F90, kItems = 0x07BD5BE8, kGroups = 0x07BD5A40, kPartList = 0x0AB83EB8, kPartHeap = 0x0AB83EC0;
constexpr size_t kItem = 0x90, kGroup = 0x40, kPart = 0x60, kEnough = 8;
const wchar_t* const kNoName = L"No name yet";
struct Row { u32 id; std::wstring name, group; int price = 0; };
struct Known { std::wstring name, group; int price = 0; };
struct Result { size_t total = 0, named = 0; std::vector<Row> rows; std::vector<std::pair<std::wstring, int>> groups; };
std::unordered_map<u32, Known> g_known;                          // fixed after init
std::mutex g_lock; std::shared_ptr<const Result> g_result; std::atomic<bool> g_busy{false}; std::atomic<double> g_asked{-10};
std::shared_ptr<const Result> result() { std::lock_guard l(g_lock); return g_result; }

template <class T> bool readAll(u64 at, size_t n, std::vector<T>* out) { out->resize(n); return n && peek(at, out->data(), n * sizeof(T)); }
const wchar_t* classOf(u32 v) {
    switch (v) { case 0x7A5E4819: return L"Vehicle parts, no name"; case 0xC38FD3EF: return L"Weapon parts, no name"; case 0xC2286F01: case 0xB9B40A57: return L"Clothes, no name"; case 0xDD245B9C: return L"Vehicles, no name"; case 0xE68A4A98: return L"Weapons, no name"; case 0xA7BCE98F: return L"Property, no name"; case 0x6E4706C4: case 0xA6D43A68: return L"Documents and collectibles, no name"; }
    return nullptr;
}
struct Reader {
    std::unordered_map<u32, Known> found; std::unordered_set<u32> open;   // open: locked ids that still need a name
    std::unordered_map<u32, const wchar_t*> cls;
    void name(u32 id, const Known& k) { if (open.erase(id)) found[id] = k; }
    bool ids(std::vector<u32>* locked, size_t* total) {
        const u64 list = rd<u64>(base + kList); const u32 cap = rd<u32>(list), used = rd<u32>(list + 4);
        if (!list || !cap || cap > 1u << 20 || cap & (cap - 1) || !used || used > cap) return false;
        struct Slot { u32 id, pad; u64 flags; }; std::vector<Slot> s; if (!readAll(rd<u64>(list + 8), cap, &s)) return false;
        for (auto& x : s) { u8 f; if (!x.id || !x.flags || !peek(x.flags, &f, 1)) continue; ++*total; if (!(f & kUnlocked)) locked->push_back(x.id); }
        return *total > 0;
    }
    // Records of the vehicle part catalogue: +0x20 is the number the part names go by.
    void parts() {
        const u64 cat = rd<u64>(base + kPartList), heap = rd<u64>(base + kPartHeap); const u32 n = rd<u32>(cat + 0x14);
        std::vector<u32> offs; if (open.empty() || !cat || !heap || !n || n > 262144 || !readAll(rd<u64>(cat + 0x18), n, &offs)) return;
        std::sort(offs.begin(), offs.end()); offs.erase(std::unique(offs.begin(), offs.end()), offs.end());
        struct Hit { u32 id, part; u64 rec; }; std::map<size_t, std::vector<Hit>> by;
        for (size_t i = 0; i < offs.size(); ++i) {
            if (!offs[i]) continue; u32 d[kPart / 4]{}; const size_t size = i + 1 < offs.size() ? std::min<size_t>(kPart, offs[i + 1] - offs[i]) : kPart;   // never into the next record
            if (size < 0x24 || !peek(heap + offs[i], d, size & ~size_t(3))) continue;
            for (size_t k = 0; k < size / 4; ++k) if (open.count(d[k])) by[k * 4].push_back({d[k], d[8], heap + offs[i]});
        }
        while (!by.empty()) {                                    // the field with the most different matches first
            size_t at = 0, most = 0; for (auto& [o, h] : by) { std::unordered_set<u32> u; for (auto& x : h) if (open.count(x.id)) u.insert(x.id); if (u.size() > most) { most = u.size(); at = o; } }
            if (most < (at == 0x20 ? 1 : kEnough)) return;       // the part's own number needs no proof
            int n2 = 0; for (auto& x : by[at]) { Known k; if (shop::partName(x.part, rd<u32>(rd<u64>(x.rec + 0x10) + 0x0C), &k.name, &k.group)) { name(x.id, k); ++n2; } }
            logf("locked: %zu vehicle parts by field %02zX, %d with a name", most, at, n2); by.erase(at);
        }
    }
    bool known(u32 id, Known* k) const { if (const auto it = g_known.find(id); it != g_known.end()) { *k = it->second; return true; } if (const auto it = found.find(id); it != found.end()) { *k = it->second; return true; } return shop::partName(id, 0, &k->name, &k->group); }
    void items() {
        const u32 n = rd<u16>(base + kItems + 8); std::vector<u32> d; if (open.empty() || !n || !readAll(rd<u64>(base + kItems), n * kItem / 4, &d)) return;
        std::map<std::pair<size_t, size_t>, std::unordered_map<u32, u32>> by;   // (field of the locked id, field of the known one) -> pairs
        for (size_t r = 0; r + kItem / 4 <= d.size(); r += kItem / 4) {
            const wchar_t* c = nullptr; for (size_t k = 1; k < kItem / 4 && !c; ++k) c = classOf(d[r + k]);
            for (size_t a = 0; a < 4; ++a) if (open.count(d[r + a])) {
                if (c) cls.emplace(d[r + a], c);
                Known k; for (size_t b = 0; b < kItem / 4; ++b) if (b != a && d[r + b] > 0xFFFF && d[r + b] != d[r + a] && known(d[r + b], &k)) by[{a, b}].emplace(d[r + a], d[r + b]);
            }
        }
        while (!by.empty()) {
            auto best = std::max_element(by.begin(), by.end(), [](auto& x, auto& y) { return x.second.size() < y.second.size(); });
            if (best->second.size() < kEnough) return;
            std::unordered_set<u32> to; for (auto& [id, k] : best->second) to.insert(k);
            if (to.size() * 2 >= best->second.size()) {          // many ids sharing one name is a category, not a link
                logf("locked: %zu items by fields %02zX and %02zX", best->second.size(), best->first.first * 4, best->first.second * 4);
                for (auto& [id, other] : best->second) { Known k; if (known(other, &k)) name(id, k); }
            }
            by.erase(best);
        }
    }
    void groups() {
        const u32 n = rd<u16>(base + kGroups + 8); std::vector<u32> d; if (open.empty() || !n || !readAll(rd<u64>(base + kGroups), n * kGroup / 4, &d)) return;
        size_t hit = 0;
        for (size_t r = 0; r + kGroup / 4 <= d.size(); r += kGroup / 4) {
            const u32 id = d[r], many = d[r + 3]; if (!open.count(id) || !many || many > 4096) continue;
            u64 at; memcpy(&at, &d[r + 4], 8); std::vector<u32> m; if (!readAll(at, many, &m)) continue;
            for (u32 x : m) { Known k; if (!known(x, &k)) continue; if (many > 1) k.name += L" and " + std::to_wstring(many - 1) + L" more"; name(id, k); ++hit; break; }
        }
        if (hit) logf("locked: %zu groups named after what is in them", hit);
    }
    std::shared_ptr<Result> run() {
        std::vector<u32> locked; auto o = std::make_shared<Result>(); if (!ids(&locked, &o->total)) return nullptr;
        open.insert(locked.begin(), locked.end());
        for (u32 id : locked) if (const auto it = g_known.find(id); it != g_known.end()) name(id, it->second);
        parts(); items(); groups();
        for (u32 id : locked) {
            Row r{id}; if (const auto it = found.find(id); it != found.end()) { r.name = it->second.name; r.group = it->second.group; r.price = it->second.price; ++o->named; }
            else { wchar_t b[12]; swprintf_s(b, L"%08X", id); r.name = b; const auto c = cls.find(id); r.group = c == cls.end() ? kNoName : c->second; }
            o->rows.push_back(std::move(r));
        }
        std::sort(o->rows.begin(), o->rows.end(), [](const Row& a, const Row& b) { return a.group != b.group ? a.group < b.group : a.name != b.name ? a.name < b.name : a.id < b.id; });
        std::map<std::wstring, int> g; for (auto& r : o->rows) ++g[r.group];
        o->groups.assign(g.begin(), g.end()); auto last = [](const std::wstring& s) { return s == kNoName ? 2 : s.find(L", no name") != std::wstring::npos ? 1 : 0; };
        std::stable_sort(o->groups.begin(), o->groups.end(), [&](auto& a, auto& b) { return last(a.first) != last(b.first) ? last(a.first) < last(b.first) : a.second > b.second; });
        return o;
    }
};
void save(const Result& r) {
    std::ofstream f(g_data + L"\\locked.txt", std::ios::trunc | std::ios::binary); if (!f) return;
    f << "Still locked: " << r.rows.size() << " of " << r.total << ". Named: " << r.named << ".\r\n";
    for (auto& [g, n] : r.groups) { f << "\r\n" << narrow(g) << " (" << n << ")\r\n"; for (auto& x : r.rows) if (x.group == g) { char b[12]; snprintf(b, sizeof b, "%08X", x.id); f << "  " << b << "  " << narrow(x.name); if (x.price) f << "  $" << x.price; f << "\r\n"; } }
}
void refresh() {
    if (!base || g_busy.exchange(true)) return;
    std::thread([] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); const double t = nowSec(); static size_t last = ~size_t(0);
        auto r = Reader().run(); if (r) { if (r->rows.size() != last) { last = r->rows.size(); save(*r); logf("locked: %zu of %zu, %zu named, %.2f s", r->rows.size(), r->total, r->named, nowSec() - t); } }
        { std::lock_guard l(g_lock); g_result = r; } g_busy = false;
    }).detach();
}
Items groupPage(const std::wstring& g) {
    Items o; const auto r = result(); if (!r) return {info(L"Reading the list\u2026", L"")};
    for (auto& x : r->rows) if (x.group == g) o.push_back(info(x.name, x.price ? L"$" + std::to_wstring(x.price) : L""));
    if (o.empty()) o.push_back(info(L"Nothing here is locked any more", L"")); return o;
}
}  // namespace

namespace locked {
void init() {
    std::istringstream in(resourceText(107)); std::string l;
    while (std::getline(in, l)) {
        if (!l.empty() && l.back() == '\r') l.pop_back(); const size_t a = l.find('|'), b = l.find('|', a + 1), c = l.find('|', b + 1); if (a == std::string::npos || b == std::string::npos || c == std::string::npos) continue;
        g_known[u32(strtoul(l.c_str(), nullptr, 16))] = {widen(l.substr(a + 1, b - a - 1)), widen(l.substr(b + 1, c - b - 1)), atoi(&l[c + 1])};
    }
    std::istringstream guns(resourceText(103));
    while (std::getline(guns, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); const size_t a = l.find('|'); if (a != std::string::npos) g_known.emplace(u32(strtoul(l.c_str(), nullptr, 16)), Known{widen(l.substr(a + 1)), L"Weapons and ammo"}); }
    logf("locked: %zu names", g_known.size());
}
std::wstring summary() { const auto r = result(); return r ? std::to_wstring(r->rows.size()) : L""; }
Items page() {
    const double t = nowSec(); if (t - g_asked > 2) refresh(); g_asked = t;   // the menu rebuilds an open page several times a second: only a fresh visit reads again
    const auto r = result(); if (!r) return {info(g_busy ? L"Reading the list\u2026" : L"Nothing to read yet", L"", L"The game fills its list of unlocks once your story is loaded.")};
    Items o{info(L"Still locked", std::to_wstring(r->rows.size()) + L" of " + std::to_wstring(r->total), L"What your save hasn't unlocked yet, whether Unlock everything is on or not. Also written to DiVIne\\locked.txt.")};
    for (auto& [g, n] : r->groups) { Item i = link(g, [g] { return groupPage(g); }, g == kNoName ? L"DiVIne knows these only by number. Some may be story steps rather than things to buy." : L""); i.icon = 0xE785; i.value = [n] { return std::to_wstring(n); }; o.push_back(i); }
    return o;
}
}  // namespace locked
