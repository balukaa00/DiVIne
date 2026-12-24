#include "theme.h"
#include "game.h"
#include "store.h"
#include <algorithm>
#include <cmath>

namespace {
using theme::Colours;
struct Preset { const wchar_t* name; Colours c; };
const Preset kPresets[] = {
    {L"DiVIne", {0x090909, 0xFFFFFF, 0xFFFFFF}},   {L"Paper", {0xF4F4F4, 0x0A0A0A, 0x0A0A0A, 97}}, {L"Graphite", {0x1E1F22, 0xF2F3F5, 0xD6D8DC}},
    {L"Vice", {0x140B1C, 0xFDEFF8, 0xFF5FA8}},     {L"Ocean Drive", {0x071A1F, 0xE9FBFC, 0x3FE0D0}}, {L"Sunset", {0x1C0F0C, 0xFFF1E6, 0xFF8A4C}},
    {L"Midnight", {0x0A1024, 0xEAF0FF, 0x7FA6FF}}, {L"Swamp", {0x0C140D, 0xEFF7EA, 0x9BD36A}},     {L"Neon", {0x050505, 0xF4FFF0, 0xB6FF3C}},
    {L"Gold", {0x100D07, 0xFFF8E6, 0xF0BE4A}},     {L"Crimson", {0x120708, 0xFFEFEF, 0xE5383B}},   {L"Lavender", {0x15121F, 0xF5F1FF, 0xB9A2FF}},
    {L"Sand", {0xF2E8D8, 0x2A2118, 0xB4552D, 97}}, {L"Mint", {0xE9F5EF, 0x10261C, 0x1F7A55, 97}},
};
struct Named { const wchar_t* name; uint32_t rgb; };
const Named kColours[] = {
    {L"Black", 0x090909}, {L"Charcoal", 0x1E1F22}, {L"Grey", 0x808080}, {L"Silver", 0xD6D8DC}, {L"White", 0xFFFFFF}, {L"Cream", 0xF2E8D8},
    {L"Red", 0xE5383B}, {L"Coral", 0xFF7A66}, {L"Orange", 0xFF8A4C}, {L"Gold", 0xF0BE4A}, {L"Yellow", 0xFFE14D}, {L"Lime", 0xB6FF3C}, {L"Green", 0x4CC46A}, {L"Mint", 0x8FE8C0}, {L"Teal", 0x3FE0D0},
    {L"Sky", 0x6FC8FF}, {L"Blue", 0x3D7BFF}, {L"Navy", 0x0A1024}, {L"Violet", 0x8A5CFF}, {L"Lavender", 0xB9A2FF}, {L"Magenta", 0xE04CD0}, {L"Pink", 0xFF5FA8}, {L"Rose", 0xFFC2D4}, {L"Brown", 0x5A3A26},
};
OptI back("theme_background", 0x090909), text("theme_text", 0xFFFFFF), mark("theme_highlight", 0xFFFFFF), corners("theme_corners", 0);
OptF opacity("theme_opacity", 95);
Book g_mine(L"themes.txt");
Colours g_preview; int g_asked = 0;                              // g_asked: frames the preview still has
std::atomic<float> g_rgb[3];                                     // what the three sliders move

double light(uint32_t c) { double o = 0; const double k[] = {0.2126, 0.7152, 0.0722}; for (int i = 0; i < 3; ++i) { const double v = (c >> (16 - 8 * i) & 255) / 255.0; o += k[i] * (v <= 0.04045 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4)); } return o; }
uint32_t readable(uint32_t on) { return theme::contrast(on, 0x000000) >= theme::contrast(on, 0xFFFFFF) ? 0x000000 : 0xFFFFFF; }
Colours chosen() { return {uint32_t(int(back)) & 0xFFFFFF, uint32_t(int(text)) & 0xFFFFFF, uint32_t(int(mark)) & 0xFFFFFF, std::clamp(int(std::lround(opacity)), 50, 100), std::clamp(int(corners), 0, 2)}; }
Colours ready(Colours c) {                                       // whatever was picked, the menu can always be read
    if (theme::contrast(c.back, c.text) < 3) c.text = readable(c.back);
    c.ink = readable(c.mark);
    c.outline = theme::contrast(c.mark, c.back) < 1.5; return c;
}
void use(const Colours& c) { back = int(c.back); text = int(c.text); mark = int(c.mark); opacity = float(c.opacity); corners = c.corners; saveOptions(); }
void preview(const Colours& c) { g_preview = c; g_asked = 1; }
std::string pack(const Colours& c) { char b[64]; snprintf(b, sizeof b, "%06X,%06X,%06X,%d,%d", c.back, c.text, c.mark, c.opacity, c.corners); return b; }
bool unpack(const std::string& s, Colours* c) { Colours o; if (sscanf_s(s.c_str(), "%x,%x,%x,%d,%d", &o.back, &o.text, &o.mark, &o.opacity, &o.corners) != 5) return false; o.back &= 0xFFFFFF; o.text &= 0xFFFFFF; o.mark &= 0xFFFFFF; o.opacity = std::clamp(o.opacity, 50, 100); o.corners = std::clamp(o.corners, 0, 2); *c = o; return true; }
std::wstring hex(uint32_t c) { wchar_t b[10]; swprintf_s(b, L"#%06X", c); return b; }

OptI& slot(int which) { return which == 0 ? back : which == 1 ? text : mark; }
Colours with(int which, uint32_t rgb) { Colours c = chosen(); (which == 0 ? c.back : which == 1 ? c.text : c.mark) = rgb; return c; }
Items colourPage(int which) {
    const uint32_t at = uint32_t(int(slot(which))) & 0xFFFFFF; for (int i = 0; i < 3; ++i) g_rgb[i] = float(at >> (16 - 8 * i) & 255);
    Items o; Item in = input(L"Type a colour\u2026", [which](const std::wstring& s) {
        std::wstring d; for (wchar_t ch : s) if (iswxdigit(ch)) d += ch; else if (ch != L'#' && ch != L' ') d += L'?';
        if (d.size() == 3) d = {d[0], d[0], d[1], d[1], d[2], d[2]}; if (d.size() != 6 || d.find(L'?') != std::wstring::npos) return toast(L"Type it like #FF5FA8");
        slot(which) = int(wcstoul(d.c_str(), nullptr, 16)); saveOptions(); }, L"A colour code, like #FF5FA8.");
    in.rgb = int(at); in.value = [at] { return hex(at); }; o.push_back(in);
    const wchar_t* names[] = {L"Red amount", L"Green amount", L"Blue amount"};
    for (int i = 0; i < 3; ++i) { Item s; s.kind = Kind::Slider; s.label = names[i]; s.num = &g_rgb[i]; s.lo = 0; s.hi = 255; s.step = 5; s.icon = 0xE9E9; s.local = [which] { slot(which) = int(g_rgb[0]) << 16 | int(g_rgb[1]) << 8 | int(g_rgb[2]); }; o.push_back(s); }
    for (auto& k : kColours) { Item i = action(k.name, {}); i.rgb = int(k.rgb); i.local = [which, rgb = k.rgb] { slot(which) = int(rgb); saveOptions(); }; i.hover = [which, rgb = k.rgb] { preview(with(which, rgb)); }; if (at == k.rgb) i.value = [] { return std::wstring(L"In use"); }; o.push_back(i); }
    return o;
}
Item colourLink(const wchar_t* label, int which, const wchar_t* hint) { Item i = link(label, [which] { return colourPage(which); }, hint); i.rgb = int(slot(which)) & 0xFFFFFF; i.value = [which] { return hex(uint32_t(int(slot(which))) & 0xFFFFFF); }; return i; }
Items minePage() {
    BookPage p{&g_mine, L"Save this theme\u2026", L"Keeps the colours you have now under a name.", L"Uses this theme.", L"Put the current colours here", L"No themes of yours yet", 0xE790};
    p.onSave = [](std::wstring n) { const std::wstring got = g_mine.add(n, L"My theme", pack(chosen())); toast(got.empty() ? L"Couldn't save it" : L"Saved " + got); };
    p.onUse = [](Book::Entry e) { Colours c; if (unpack(e.data, &c)) use(c); else toast(L"That theme can't be read"); };
    p.onReplace = [](std::wstring n) { toast(g_mine.replace(n, pack(chosen())) ? L"Updated " + n : L"Couldn't save it"); };
    p.value = [](const Book::Entry& e) { Colours c; return unpack(e.data, &c) && c == chosen() ? std::wstring(L"In use") : std::wstring(); };
    return bookPage(p);
}
Items makePage() {
    Item op; op.kind = Kind::Slider; op.label = L"Opacity"; op.num = &opacity; op.lo = 50; op.hi = 100; op.step = 5; op.unit = L"%"; op.icon = 0xE7B3; op.hint = L"Lower lets the game show through.";
    Item co; co.kind = Kind::Choice; co.label = L"Corners"; co.pick = &corners; co.options = {L"Round", L"Slight", L"Square"}; co.icon = 0xE7FB;
    Item mine = link(L"Save and my themes", minePage, L"Save these colours, or go back to ones you saved."); mine.icon = 0xE74E;
    Item other = action(L"Swap background and text", {}, L"Dark becomes light, and the other way round."); other.icon = 0xE8AB; other.local = [] { const int b = back; back = int(text); text = b; saveOptions(); };
    return {colourLink(L"Background", 0, L"The panel itself."), colourLink(L"Text", 1, L"Text, icons and lines. If it can't be read on the background, black or white is used instead."), colourLink(L"Highlight", 2, L"The block on the selected row, and switches that are on."), op, co, other, mine};
}
}  // namespace

namespace theme {
double contrast(uint32_t a, uint32_t b) { const double x = light(a), y = light(b); return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05); }
void init() { g_mine.load(); }
Colours now() { return ready(g_asked > 0 ? g_preview : chosen()); }
void frame() { if (g_asked > 0) --g_asked; }
std::wstring name() { const Colours c = chosen(); for (auto& p : kPresets) if (p.c == c) return p.name; for (auto& e : g_mine.all()) if (Colours m; unpack(e.data, &m) && m == c) return e.name; return L"Your own"; }
Items page() {
    const Colours c = chosen(); Item make = link(L"Make your own", makePage, L"Pick every colour yourself, starting from the theme you're using now."); make.icon = 0xE790; if (name() == L"Your own") make.value = [] { return std::wstring(L"In use"); };
    Items o{make};
    for (auto& e : g_mine.all()) if (Colours m; unpack(e.data, &m)) { Item i = action(e.name, {}, L"One of yours. Rename or delete it under Make your own."); i.rgb = int(m.mark); i.local = [m] { use(m); }; i.hover = [m] { preview(m); }; if (m == c) i.value = [] { return std::wstring(L"In use"); }; o.push_back(i); }
    for (auto& p : kPresets) { Item i = action(p.name, {}, L"Shown while it's selected. Press Enter to keep it."); i.rgb = int(p.c.mark); i.local = [c = p.c] { use(c); }; i.hover = [c = p.c] { preview(c); }; if (p.c == c) i.value = [] { return std::wstring(L"In use"); }; o.push_back(i); }
    return o;
}
}  // namespace theme
