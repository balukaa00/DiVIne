// The overlay. Click-through layered windows drawn in software, so nothing here touches the game's renderer
// or its frame generation. One idea runs through it: a solid block that slides to whatever is selected
// and inverts the text it passes over. Colours come from the theme: a grey here is a shade between its background and its text.
#include "ui.h"
#include "pictures.h"
#include "game.h"
#include "menu.h"
#include "pad.h"
#include "shortcuts.h"
#include "theme.h"
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <deque>
#include <mutex>
using Microsoft::WRL::ComPtr;

std::atomic<bool> g_menuOpen{false}, g_typing{false};
std::atomic<bool> g_padMode{false}, g_padSony{true};               // the menu was last driven with a controller, and which kind
int g_testMods = -1;                                             // tests: Ctrl and Shift as if held, whatever the real keyboard says
RECT g_testView{};                                               // tests: pretend a focused game window is here
namespace {
// ------------------------------------------------------------------ drawing surface
ComPtr<ID2D1Factory> g_d2d; ComPtr<IDWriteFactory> g_dw; const wchar_t* g_face = L"Segoe UI"; const wchar_t* g_iconFace = L"Segoe MDL2 Assets";
enum Font { Body, Strong, Small, Title, Mark, Big, Icon, Tiny, FontCount };
ComPtr<IDWriteTextFormat> g_fonts[FontCount]; float g_fontScale = 0; constexpr wchar_t kHanger = 1;              // the one icon the Windows font lacks

bool initFactories() {
    if (g_d2d) return true;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, g_d2d.GetAddressOf()))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(g_dw.GetAddressOf())))) return false;
    ComPtr<IDWriteFontCollection> c; UINT32 i; BOOL has = FALSE;
    if (SUCCEEDED(g_dw->GetSystemFontCollection(&c)) && SUCCEEDED(c->FindFamilyName(L"Segoe UI Variable Text", &i, &has)) && has) g_face = L"Segoe UI Variable Text";
    if (c && SUCCEEDED(c->FindFamilyName(L"Segoe Fluent Icons", &i, &has)) && has) g_iconFace = L"Segoe Fluent Icons";
    return true;
}
void fonts(float s) {
    if (s == g_fontScale) return;
    g_fontScale = s;
    const struct { float size; DWRITE_FONT_WEIGHT w; } d[FontCount] = {{15.5f, DWRITE_FONT_WEIGHT_NORMAL}, {15.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, {13, DWRITE_FONT_WEIGHT_NORMAL}, {24, DWRITE_FONT_WEIGHT_SEMI_BOLD}, {24, DWRITE_FONT_WEIGHT_BOLD}, {40, DWRITE_FONT_WEIGHT_SEMI_BOLD}, {18, DWRITE_FONT_WEIGHT_NORMAL}, {11.5f, DWRITE_FONT_WEIGHT_BOLD}};
    for (int k = 0; k < FontCount; ++k) {
        g_fonts[k].Reset(); g_dw->CreateTextFormat(k == Icon ? g_iconFace : g_face, nullptr, d[k].w, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, d[k].size * s, L"", &g_fonts[k]);
        g_fonts[k]->SetWordWrapping(k == Small ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
        g_fonts[k]->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        ComPtr<IDWriteInlineObject> dots; g_dw->CreateEllipsisTrimmingSign(g_fonts[k].Get(), &dots); const DWRITE_TRIMMING t{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0}; g_fonts[k]->SetTrimming(&t, dots.Get());
    }
}
theme::Colours g_th = theme::Colours{};                             // what this frame is drawn with
constexpr float kMark = 2, kInk = 3;                             // in place of a grey: the highlight, and what is written on it
struct Surface {                                                 // a premultiplied bitmap Direct2D can draw on and a layered window can show
    int w = 0, h = 0; HDC dc = nullptr; HBITMAP bmp = nullptr; HGDIOBJ old = nullptr; void* bits = nullptr; ComPtr<ID2D1DCRenderTarget> rt; ComPtr<ID2D1SolidColorBrush> brush; bool on = false;   // on: drawing over the highlight, so greys run from its text colour to the highlight itself
    D2D1_COLOR_F shade(float g, float a = 1) const {
        const uint32_t from = on ? g_th.ink : g_th.back, to = on ? g_th.mark : g_th.text; if (g == kMark) return D2D1::ColorF(g_th.mark, a); if (g == kInk) return D2D1::ColorF(g_th.ink, a);
        const float k = std::clamp(on ? g : (g - 0.035f) / 0.965f, 0.f, 1.f); auto mix = [&](int s) { return (float(from >> s & 255) * (1 - k) + float(to >> s & 255) * k) / 255; }; return D2D1::ColorF(mix(16), mix(8), mix(0), a);
    }
    static float curve(D2D1_RECT_F r, float rad) { return rad * 2 >= std::min(r.right - r.left, r.bottom - r.top) - 1 ? rad : rad * (g_th.corners == 0 ? 1.f : g_th.corners == 1 ? 0.45f : 0.f); }   // circles and pills stay what they are
    bool size(int nw, int nh) {
        if (nw == w && nh == h && rt) return true;
        if (dc) { SelectObject(dc, old); DeleteObject(bmp); DeleteDC(dc); dc = nullptr; }
        rt.Reset(); brush.Reset(); w = nw; h = nh;
        BITMAPINFO bi{}; bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
        dc = CreateCompatibleDC(nullptr); bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0); if (!bmp) return false; old = SelectObject(dc, bmp);
        const auto p = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
        const RECT r{0, 0, w, h};
        if (FAILED(g_d2d->CreateDCRenderTarget(&p, &rt)) || FAILED(rt->BindDC(dc, &r))) { rt.Reset(); return false; }
        rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); rt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1), &brush);
        return true;
    }
    void fill(D2D1_RECT_F r, float grey, float a = 1) { brush->SetColor(shade(grey, a)); rt->FillRectangle(r, brush.Get()); }
    void round(D2D1_RECT_F r, float rad, float grey, float a = 1) { rad = curve(r, rad); brush->SetColor(shade(grey, a)); rt->FillRoundedRectangle(D2D1::RoundedRect(r, rad, rad), brush.Get()); }
    void swatch(D2D1_RECT_F r, float rad, uint32_t rgb) { brush->SetColor(D2D1::ColorF(rgb)); rt->FillRoundedRectangle(D2D1::RoundedRect(r, rad, rad), brush.Get()); }
    void ring(D2D1_RECT_F r, float rad, float grey, float t) { rad = std::max(curve(r, rad), t / 2); brush->SetColor(shade(grey)); rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(r.left + t / 2, r.top + t / 2, r.right - t / 2, r.bottom - t / 2), rad - t / 2, rad - t / 2), brush.Get(), t); }
    void icon(wchar_t g, D2D1_RECT_F r, float grey) {
        if (g != kHanger) { text(std::wstring(1, g), Icon, r, grey, DWRITE_TEXT_ALIGNMENT_CENTER); return; }
        static ComPtr<ID2D1PathGeometry> hanger; static ComPtr<ID2D1StrokeStyle> style;   // 20 x 20 units
        if (!hanger) {
            ComPtr<ID2D1GeometrySink> k; g_d2d->CreatePathGeometry(&hanger); hanger->Open(&k);
            k->BeginFigure({7.7f, 5.2f}, D2D1_FIGURE_BEGIN_HOLLOW); k->AddArc({{12.3f, 5.2f}, {2.3f, 2.3f}, 0, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL}); k->AddBezier({{12.3f, 6.9f}, {10, 6.7f}, {10, 8.7f}}); k->EndFigure(D2D1_FIGURE_END_OPEN);
            k->BeginFigure({10, 8.7f}, D2D1_FIGURE_BEGIN_HOLLOW); k->AddLine({18, 13.9f}); k->AddBezier({{19.2f, 14.8f}, {18.7f, 16.3f}, {17.3f, 16.3f}}); k->AddLine({2.7f, 16.3f}); k->AddBezier({{1.3f, 16.3f}, {0.8f, 14.8f}, {2, 13.9f}}); k->EndFigure(D2D1_FIGURE_END_CLOSED); k->Close();
            g_d2d->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND), nullptr, 0, &style);
        }
        const float u = g_fontScale * 0.9f; D2D1_MATRIX_3X2_F old; rt->GetTransform(&old); rt->SetTransform(D2D1::Matrix3x2F::Scale(u, u) * D2D1::Matrix3x2F::Translation((r.left + r.right) / 2 - 10 * u, (r.top + r.bottom) / 2 - 10 * u) * *D2D1::Matrix3x2F::ReinterpretBaseType(&old));
        brush->SetColor(shade(grey)); rt->DrawGeometry(hanger.Get(), brush.Get(), 1.25f, style.Get()); rt->SetTransform(old);
    }
    void text(const std::wstring& s, Font f, D2D1_RECT_F r, float grey, DWRITE_TEXT_ALIGNMENT al = DWRITE_TEXT_ALIGNMENT_LEADING) {
        if (s.empty() || r.right <= r.left) return;
        g_fonts[f]->SetTextAlignment(al); brush->SetColor(shade(grey)); rt->DrawText(s.c_str(), UINT32(s.size()), g_fonts[f].Get(), r, brush.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    float button(uint32_t b, float x, float mid, float grey, float hole) {   // a pad button at x, centred on mid; returns its width
        const bool sony = g_padSony; const float u = g_fontScale, d = 20 * u;
        if (b == pad::L1 || b == pad::R1) { const std::wstring t = b == pad::L1 ? (sony ? L"L1" : L"LB") : (sony ? L"R1" : L"RB"); const float w = 28 * u; round(D2D1::RectF(x, mid - 9 * u, x + w, mid + 9 * u), 6 * u, grey); text(t, Tiny, D2D1::RectF(x, mid - 9 * u, x + w, mid + 9 * u), hole, DWRITE_TEXT_ALIGNMENT_CENTER); return w; }
        round(D2D1::RectF(x, mid - d / 2, x + d, mid + d / 2), d / 2, grey); const float cx = x + d / 2, q = 4 * u, t = 1.6f * u;
        if (!sony) { text(b == pad::A ? L"A" : b == pad::B ? L"B" : b == pad::X ? L"X" : L"Y", Tiny, D2D1::RectF(x, mid - d / 2, x + d, mid + d / 2), hole, DWRITE_TEXT_ALIGNMENT_CENTER); return d; }
        brush->SetColor(shade(hole)); auto line = [&](float x0, float y0, float x1, float y1) { rt->DrawLine({cx + x0, mid + y0}, {cx + x1, mid + y1}, brush.Get(), t); };
        if (b == pad::A) { line(-q, -q, q, q); line(-q, q, q, -q); } else if (b == pad::B) rt->DrawEllipse(D2D1::Ellipse({cx, mid}, q * 1.1f, q * 1.1f), brush.Get(), t); else if (b == pad::X) rt->DrawRectangle(D2D1::RectF(cx - q, mid - q, cx + q, mid + q), brush.Get(), t);
        else { const float h = q * 1.15f; line(0, -h - 0.5f * u, h, q * 0.8f); line(h, q * 0.8f, -h, q * 0.8f); line(-h, q * 0.8f, 0, -h - 0.5f * u); }
        return d;
    }
    static float width(const std::wstring& s, Font f) { ComPtr<IDWriteTextLayout> l; DWRITE_TEXT_METRICS m{}; g_fonts[f]->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING); if (FAILED(g_dw->CreateTextLayout(s.c_str(), UINT32(s.size()), g_fonts[f].Get(), 4000, 200, &l))) return 0; l->GetMetrics(&m); return m.widthIncludingTrailingWhitespace; }
};
D2D1_RECT_F R(float x, float y, float w, float h) { return D2D1::RectF(x, y, x + w, y + h); }
struct Spring {                                                  // critically damped: fast, no bounce
    float at = 0, vel = 0; bool fresh = true;
    bool step(float to, float dt, float k = 26) {
        if (fresh) { at = to; fresh = false; return false; }
        const float d = at - to, tmp = (vel + k * d) * dt, e = expf(-k * dt); at = to + (d + tmp) * e; vel = (vel - k * tmp) * e;
        if (fabsf(at - to) < 0.2f && fabsf(vel) < 4) { at = to; vel = 0; return false; }
        return true;
    }
};

// ------------------------------------------------------------------ menu state (UI thread only)
constexpr float kPad = 24, kNavW = 200, kBodyW = 456, kHead = 78, kList = kHead + 8, kRow = 40, kFoot = 72; constexpr int kRows = 14;
constexpr float kPanelW = kNavW + kBodyW, kEnd = kList + kRow * kRows + 8, kPanelH = kEnd + kFoot;
struct Page { std::wstring title; std::function<Items()> build; Items items; int sel = 0; float top = 0; std::wstring id; };   // id: the path to it, empty when its rows can't be favourites
int g_section = 0; bool g_inNav = true; std::vector<Page> g_pages; int g_armed = -1; double g_built = 0;
enum class Mode { Browse, Search, Input, Key } g_mode = Mode::Browse; std::wstring g_typed; std::function<void(const std::wstring&)> g_submit; std::wstring g_prompt; std::wstring g_keyId, g_keyName;
Spring g_bx, g_by, g_bw, g_scroll; double g_openedAt = 0, g_dirtyOptions = 0;

Page& page() { return g_pages.back(); }
int count() { return int(page().items.size()); }
void clampSel() { Page& p = page(); p.sel = std::clamp(p.sel, 0, std::max(0, count() - 1)); const int maxTop = std::max(0, count() - kRows); int top = int(p.top); if (p.sel < top) top = p.sel; if (p.sel >= top + kRows) top = p.sel - kRows + 1; p.top = float(std::clamp(top, 0, maxTop)); }
void rebuild() { Page& p = page(); p.items = p.build ? p.build() : Items{}; g_built = nowSec(); clampSel(); }
void openSection(int s) { g_section = s; g_pages.clear(); g_pages.push_back({sections()[s].title, sections()[s].build}); page().id = sections()[s].title; g_scroll.fresh = true; g_armed = -1; rebuild(); }
std::wstring rowId(const Item& i) { return !i.id.empty() ? i.id : page().id.empty() ? L"" : page().id + shortcuts::kSep + i.label; }
void leaveText() { const bool wasSearch = g_mode == Mode::Search; g_mode = Mode::Browse; g_typing = false; g_typed.clear(); if (wasSearch) { openSection(g_section); g_inNav = true; } }
void startSearch() { g_mode = Mode::Search; g_typing = true; g_typed.clear(); g_inNav = false; g_pages.clear(); g_pages.push_back({L"Search", [] { return searchAll(g_typed); }}); g_scroll.fresh = true; rebuild(); }

bool scriptsAlive() { return game::state == game::State::Running; }
void runAct(const Item& i) { if (i.local) i.local(); if (i.act) { if (scriptsAlive()) game::post(i.act); else toast(L"That works once you're in the game"); } }
void changed(const Item& i) { g_dirtyOptions = nowSec(); if (i.local) i.local(); if (i.act && i.kind != Kind::Choice) { if (scriptsAlive()) game::post(i.act); } }
void adjust(int dir) {
    if (page().items.empty()) return; Item& i = page().items[page().sel];
    if (i.kind == Kind::Toggle) { *i.on = !*i.on; changed(i); }
    else if (i.kind == Kind::Choice) { const int n = int(i.options.size()); *i.pick = (std::clamp(int(*i.pick), 0, n - 1) + dir + n) % n; changed(i); }
    else if (i.kind == Kind::Slider) { const float v = std::round((*i.num + dir * i.step) / i.step) * i.step; *i.num = std::clamp(v, i.lo, i.hi); changed(i); }
}
void freezeSearch() { if (g_mode == Mode::Search) { g_mode = Mode::Browse; g_typing = false; g_pages.front().build = [q = g_typed] { return searchAll(q); }; g_typed.clear(); } }   // the results become a normal list
void rowOptions() {                                              // F4: favourite, hotkey
    if (g_inNav || page().items.empty()) return; const Item i = page().items[page().sel]; const std::wstring id = rowId(i);
    if (id.empty() || (i.kind == Kind::Info && i.id.empty())) return;
    freezeSearch(); g_armed = -1; std::wstring name = i.label; while (!name.empty() && name.back() == L'\u2026') name.pop_back();
    g_pages.push_back({name, [id, name] { return shortcuts::options(id, name, false); }}); g_scroll.fresh = true; rebuild();
}
void runHotkey(int key) {                                        // the menu can be closed
    shortcuts::Entry e; if (!shortcuts::entryFor(key, &e)) return;
    Item i; if (!findItem(e.id, i)) { toast(e.name + L" isn't available right now"); return; }
    if (i.kind == Kind::Toggle) { *i.on = !*i.on; changed(i); toast(e.name + (*i.on ? L" on" : L" off")); }
    else if (i.kind == Kind::Choice) { if (i.act) { runAct(i); return; } const int n = int(i.options.size()); if (!n) return; *i.pick = (std::clamp(int(*i.pick), 0, n - 1) + 1) % n; changed(i); toast(e.name + L": " + i.options[*i.pick]); }
    else if (i.kind == Kind::Action && !i.confirm) runAct(i);
}
void takeKey(int vk, int mods) {
    if (vk == VK_ESCAPE) { leaveText(); return; }
    if (const wchar_t* why = shortcuts::refuse(vk)) { toast(why); return; }
    const int key = vk | mods; shortcuts::Entry was; const bool moved = shortcuts::entryFor(key, &was) && was.id != g_keyId;
    shortcuts::bind(key, g_keyId, g_keyName); toast(shortcuts::keyName(key) + L" is now " + g_keyName + (moved ? L", not " + was.name : L"")); leaveText(); rebuild();
}
void enter() {
    if (page().items.empty()) return; const Item i = page().items[page().sel];
    if (i.confirm && g_armed != page().sel) { g_armed = page().sel; return; }
    g_armed = -1;
    switch (i.kind) {
        case Kind::Toggle: adjust(1); break;
        case Kind::Choice: if (i.act) runAct(i); else adjust(1); break;
        case Kind::Action: runAct(i); break;
        case Kind::Link: { const std::wstring id = rowId(i); freezeSearch(); g_pages.push_back({i.label, i.page}); page().id = id; g_scroll.fresh = true; rebuild(); break; }
        case Kind::Input: g_mode = Mode::Input; g_typing = true; g_typed.clear(); g_submit = i.text; g_prompt = i.label; while (!g_prompt.empty() && g_prompt.back() == L'\u2026') g_prompt.pop_back(); break;
        default: break;
    }
    if (g_mode != Mode::Input && g_mode != Mode::Key) rebuild();
}
void back() {
    g_armed = -1;
    if (g_inNav) { g_menuOpen = false; return; }
    if (g_pages.size() > 1) { g_pages.pop_back(); g_scroll.fresh = true; rebuild(); return; }
    if (page().title == L"Search") openSection(g_section);
    g_inNav = true;
}
void setOpen(bool o) { g_menuOpen = o; if (o) { g_mode = Mode::Browse; g_typing = false; g_typed.clear(); g_armed = -1; g_openedAt = nowSec(); if (g_pages.empty()) openSection(shortcuts::favourites().empty() ? 1 : 0); else rebuild(); } else { g_mode = Mode::Browse; g_typing = false; if (!g_pages.empty() && page().title == L"Search") { openSection(g_section); g_inNav = true; } } }
void move(int d) { Page& p = page(); const int n = count(); if (!n) return; g_armed = -1; if (abs(d) == 1) p.sel = (p.sel + d + n) % n; else p.sel = std::clamp(p.sel + d, 0, n - 1); clampSel(); }
void onKey(int vk, wchar_t ch, int mods = 0) {
    if (g_mode == Mode::Key) { takeKey(vk, mods); return; }
    if (g_mode != Mode::Browse) {
        if (g_mode == Mode::Search && vk == VK_F4) { rowOptions(); return; }
        if (vk == VK_ESCAPE) { leaveText(); return; }
        if (vk == VK_RETURN) { if (g_mode == Mode::Input) { auto f = g_submit; auto t = g_typed; g_mode = Mode::Browse; g_typing = false; g_typed.clear(); if (f && !t.empty()) f(t); rebuild(); } else enter(); return; }
        if (vk == VK_BACK) { if (g_typed.empty()) { leaveText(); return; } g_typed.pop_back(); if (g_mode == Mode::Search) { page().sel = 0; rebuild(); } return; }
        if (g_mode == Mode::Search && (vk == VK_UP || vk == VK_DOWN)) { move(vk == VK_UP ? -1 : 1); return; }
        if (ch >= 32 && g_typed.size() < 48) { g_typed += ch; if (g_mode == Mode::Search) { page().sel = 0; rebuild(); } }
        return;
    }
    const int nav = int(sections().size());
    switch (vk) {
        case VK_UP: case VK_NUMPAD8: if (g_inNav) openSection((g_section + nav - 1) % nav); else move(-1); break;
        case VK_DOWN: case VK_NUMPAD2: if (g_inNav) openSection((g_section + 1) % nav); else move(1); break;
        case VK_PRIOR: if (!g_inNav) move(-kRows + 1); break;
        case VK_NEXT: if (!g_inNav) move(kRows - 1); break;
        case VK_HOME: if (!g_inNav) move(-100000); break;
        case VK_END: if (!g_inNav) move(100000); break;
        case VK_LEFT: case VK_NUMPAD4: if (!g_inNav) { const Kind k = page().items.empty() ? Kind::Info : page().items[page().sel].kind; if (k == Kind::Slider || k == Kind::Choice) adjust(-1); else if (g_pages.size() > 1 || k != Kind::Toggle) back(); else g_inNav = true; } break;
        case VK_RIGHT: case VK_NUMPAD6: if (g_inNav) g_inNav = false; else if (!page().items.empty()) { const Kind k = page().items[page().sel].kind; if (k == Kind::Slider || k == Kind::Choice) adjust(1); else if (k == Kind::Link) enter(); } break;
        case VK_RETURN: case VK_NUMPAD5: if (g_inNav) g_inNav = false; else enter(); break;
        case VK_BACK: case VK_NUMPAD0: back(); break;
        case VK_TAB: startSearch(); break;
        case VK_F4: rowOptions(); break;
    }
}

// ------------------------------------------------------------------ controller (UI thread)
constexpr int kBoard = 9;                                        // the on-screen keyboard covers the list from this row down
const wchar_t* const kKeys[4] = {L"1234567890", L"qwertyuiop", L"asdfghjkl-", L"zxcvbnm,._"}; int g_kr = 1, g_kc = 0;
bool board() { return g_padMode && g_mode != Mode::Browse && g_mode != Mode::Key; }
int wide() { return g_kc < 4 ? 0 : g_kc < 7 ? 1 : 2; }           // Space, Delete, Done
void done() {
    if (g_mode == Mode::Input) { onKey(VK_RETURN, 0); return; }
    if (g_typed.empty()) { leaveText(); return; }
    page().build = [q = g_typed] { return searchAll(q); }; g_mode = Mode::Browse; g_typing = false; g_typed.clear(); page().sel = 0; rebuild();   // the results become a normal list
}
void onPad(uint32_t b) {
    using namespace pad;
    if (board()) {
        const int last = 4;
        if (b == Up) g_kr = (g_kr + last) % (last + 1); else if (b == Down) g_kr = (g_kr + 1) % (last + 1);
        else if (b == Left || b == Right) { const int d = b == Right ? 1 : -1; if (g_kr < last) g_kc = (g_kc + d + 10) % 10; else { static const int at[] = {1, 5, 8}; g_kc = at[(wide() + d + 3) % 3]; } }
        else if (b == B) onKey(VK_ESCAPE, 0);
        else if (b == Y || (b == A && g_kr == last && wide() == 0)) onKey(0, L' ');
        else if (b == X || (b == A && g_kr == last && wide() == 1)) { if (!g_typed.empty()) onKey(VK_BACK, 0); }
        else if (b == A) { if (g_kr == last) done(); else onKey(0, kKeys[g_kr][g_kc]); }
        return;
    }
    if (g_mode == Mode::Key) { if (b == B) leaveText(); return; }
    const int nav = int(sections().size());
    switch (b) {
        case Up: onKey(VK_UP, 0); break; case Down: onKey(VK_DOWN, 0); break; case Left: onKey(VK_LEFT, 0); break; case Right: onKey(VK_RIGHT, 0); break;
        case A: onKey(VK_RETURN, 0); break; case B: onKey(VK_BACK, 0); break; case Y: onKey(VK_TAB, 0); break; case X: onKey(VK_F4, 0); break;
        case L1: case R1: { const int d = b == R1 ? 1 : -1; if (g_pages.size() > 1 || page().title == L"Search") move(d * (kRows - 1)); else openSection((g_section + d + nav) % nav); break; }
    }
    if (board()) g_kr = g_mode == Mode::Input ? 0 : 1, g_kc = 0;
}

// ------------------------------------------------------------------ icons (Segoe Fluent Icons; the same codes exist in MDL2)
struct Glyph { const wchar_t* label; wchar_t g; };               // matched against the start of a label
const wchar_t kSectionIcon[] = {0xE734, 0xE77B, kHanger, 0xE804, 0xF272, 0xE774, 0xE707, 0xE7C1, 0xE713};
const Glyph kIcons[] = {
    {L"God mode", 0xEA18}, {L"Heal", 0xE95E}, {L"Wanted level", 0xE734}, {L"Never wanted", 0xE733}, {L"Police ignore", 0xED1A}, {L"Everyone ignores", 0xF119}, {L"Invisible", 0xE727}, {L"Unlimited stamina", 0xE945}, {L"Unlimited breath", 0xEB42}, {L"Never ragdoll", 0xE726}, {L"Run speed", 0xE805}, {L"Super jump", 0xE74A}, {L"Jump power", 0xE74A}, {L"Noclip", 0xE709}, {L"Fly speed", 0xEC4A},
    {L"Bank", 0xE825}, {L"Add to bank", 0xE825}, {L"Keep wallet", 0xE72E}, {L"Keep bank", 0xE72E}, {L"Set wallet", 0xE70F}, {L"Add ", 0xE710},
    {L"Inseparable", 0xEB52}, {L"Steady", 0xE76E}, {L"Distant", 0xE8AB}, {L"Broken", 0xE711}, {L"Wipe everything", 0xE75C}, {L"Call off the search", 0xE721}, {L"Forget my description", 0xE727}, {L"Make witnesses forget", 0xE716}, {L"Clear crime record", 0xE8A5}, {L"Set exactly", 0xE70F}, {L"Set exact score", 0xE70F}, {L"Keep it there", 0xE72E},
    {L"Put something on", 0xE771}, {L"Own more clothes", 0xE719}, {L"Keep it after", 0xE74E}, {L"Next outfit", 0xE893}, {L"Random outfit", 0xE8B1}, {L"Clean", 0xEB42}, {L"Always clean", 0xE794}, {L"Roll in the mud", 0xE771},
    {L"Saved outfits", 0xE734}, {L"Garage", 0xE80F}, {L"Body and fitness", 0xE95E}, {L"Rest", 0xE708}, {L"People around", 0xE716}, {L"Mod shop", 0xE90F}, {L"Remove tracker", 0xE81D}, {L"Spawn by model", 0xE721}, {L"Get in after", 0xE8D7}, {L"Replace the last", 0xE72C}, {L"Repair", 0xE90F}, {L"Indestructible", 0xEA18}, {L"Refuel", 0xEC4A}, {L"Infinite fuel", 0xE945}, {L"No keys needed", 0xE785}, {L"Instant entry", 0xE8D7}, {L"Unlock this", 0xE785}, {L"Turn upright", 0xE7AD}, {L"Engine power", 0xE9F5}, {L"Extra top speed", 0xEC4A}, {L"Endless nitrous", 0xECAD}, {L"Boost key", 0xE945}, {L"Drive me", 0xE819}, {L"Cruise", 0xE909}, {L"Take the wheel", 0xE8B0}, {L"Blow it up", 0xECAD}, {L"Delete", 0xE74D},
    {L"Boats", 0xE7E3}, {L"Helicopters", 0xE709}, {L"Planes", 0xE709}, {L"Trailers", 0xE7C0}, {L"Vans", 0xE7C0}, {L"Super", 0xEC4A}, {L"Sports", 0xEC4A}, {L"Emergency", 0xEA18}, {L"Industrial", 0xE90F}, {L"Off-Road", 0xE913},
    {L"Spawn someone", 0xE8FA}, {L"They will", 0xE8D4}, {L"How many", 0xE902}, {L"Dismiss", 0xE711}, {L"Remove everything", 0xE74D},
    {L"Give everything", 0xE8A9}, {L"Unlimited ammo", 0xE81E}, {L"Never reload", 0xE72C}, {L"Explosive rounds", 0xECAD},
    {L"Time", 0xE823}, {L"Freeze the clock", 0xE769}, {L"Weather", 0xE753}, {L"Release the weather", 0xE706}, {L"Snow", 0xE9CA}, {L"Lightning", 0xE945}, {L"Game speed", 0xE916}, {L"People on", 0xE716}, {L"Traffic", 0xE804}, {L"Clear the area", 0xE74D},
    {L"Go to the waypoint", 0xE819}, {L"Go back", 0xE7A7}, {L"Saved places", 0xE734}, {L"Save this spot", 0xE74E}, {L"Go to coordinates", 0xE8B0}, {L"Go there", 0xE819},
    {L"Status", 0xE946}, {L"Find available", 0xE721}, {L"Skip:", 0xE893}, {L"Jump to chapter", 0xE8F1}, {L"Show mission", 0xE7B3},
    {L"Unlock everything", 0xE785}, {L"Show hidden items", 0xE890}, {L"Opened so far", 0xE8FD}, {L"What's still", 0xE72E}, {L"Rewind", 0xE81C}, {L"Bullet time speed", 0xEC4A}, {L"Bullet time", 0xE916}, {L"Free camera", 0xE722}, {L"Teleport to the", 0xE714}, {L"Chaos mode", 0xE8B1}, {L"Chaos every", 0xE823}, {L"Fireworks", 0xE794}, {L"Airstrike", 0xEB44}, {L"Telemetry", 0xE9D9},
    {L"Open the menu", 0xE8FD}, {L"Menu position", 0xE8AB}, {L"Pictures", 0xE8B9}, {L"Menu size", 0xE7A8}, {L"Speed in mph", 0xEC4A}, {L"Turn everything", 0xE7E8}, {L"Hotkeys", 0xE765}, {L"Plugins", 0xEA86}, {L"Load new plugins", 0xE72C}, {L"Game", 0xE7FC}, {L"Version", 0xE946},
};
wchar_t iconFor(const Item& i, const std::wstring& value, bool listed) {   // listed: a long list where names are data, not commands
    if (i.icon) return i.icon;
    if (value == L"Vehicle") return 0xE804; if (value == L"Person") return 0xE716; if (value == L"Weapon") return 0xF272; if (value == L"Place") return 0xE707; if (value == L"Item") return 0xE719;
    if (!listed) for (const Glyph& g : kIcons) if (!i.label.compare(0, wcslen(g.label), g.label)) return g.g;
    if (!listed) for (size_t k = 0; k < sections().size(); ++k) if (value == sections()[k].title) return kSectionIcon[k];
    return kSectionIcon[g_section];
}

// ------------------------------------------------------------------ drawing
std::wstring number(const Item& i) { wchar_t b[48]; swprintf_s(b, L"%.*f", i.decimals, double(*i.num)); return b + i.unit; }
void drawRow(Surface& c, const Item& i, float x, float y, float w, float s, bool ink, bool armed, bool listed) {   // ink = black on the white block
    const float fg = ink ? 0.f : 0.93f, dim = ink ? 0.32f : 0.58f, right = x + w - 16 * s, midY = y + kRow * s / 2; float edge = right;
    const std::wstring v = i.value ? i.value() : L"";
    const auto ic = R(x + 14 * s, y, 24 * s, kRow * s); const float tx = 50 * s;
    if (armed && g_padMode) { c.icon(0xE7BA, ic, fg); const float pw = c.width(L"Press ", Strong); c.text(L"Press ", Strong, R(x + tx, y, pw + 2, kRow * s), fg); const float bw = c.button(pad::A, x + tx + pw, midY, fg, 1 - fg); c.text(L"again to confirm", Strong, R(x + tx + pw + bw + 6 * s, y, 200 * s, kRow * s), fg); return; }
    if (armed) { c.icon(0xE7BA, ic, fg); c.text(L"Press Enter again to confirm", Strong, R(x + tx, y, w - tx - 16 * s, kRow * s), fg); return; }
    if (i.rgb >= 0) { const float d = 18 * s; const auto o = R(roundf((ic.left + ic.right - d) / 2), roundf(midY - d / 2), roundf(d), roundf(d)); c.swatch(o, d / 2, uint32_t(i.rgb)); c.ring(o, d / 2, ink ? 0.62f : 0.42f, std::max(1.f, roundf(s))); }
    else c.icon(iconFor(i, v, listed), ic, ink ? 0.f : 0.72f);
    if (i.kind == Kind::Toggle) {
        const bool on = *i.on; const float tw = 34 * s, th = 16 * s, t = std::max(1.f, roundf(1.25f * s)); const auto r = R(roundf(right - tw), roundf(midY - th / 2), roundf(tw), roundf(th)); const float in = 3 * s, k = r.bottom - r.top - 2 * in, rad = (r.bottom - r.top) / 2;
        if (on) { c.round(r, rad, ink ? fg : kMark); c.round(R(r.right - in - k, r.top + in, k, k), k / 2, ink ? 1.f : kInk); } else { c.ring(r, rad, dim, t); c.round(R(r.left + in + s, r.top + in + s, k - 2 * s, k - 2 * s), k / 2 - s, dim); }
        edge = r.left;
    } else if (i.kind == Kind::Slider) {
        const float bw = 104 * s, bx = right - bw, f = std::clamp((*i.num - i.lo) / (i.hi - i.lo), 0.f, 1.f), t = std::max(1.f, roundf(s)), h = 12 * s;
        c.fill(R(bx, roundf(midY - t / 2), bw, t), dim); c.fill(R(bx, roundf(midY - t * 1.5f), bw * f, t * 3), fg); c.round(R(bx + (bw - h) * f, midY - h / 2, h, h), h / 2, fg);
        c.text(number(i), Body, R(bx - 92 * s, y, 80 * s, kRow * s), fg, DWRITE_TEXT_ALIGNMENT_TRAILING); edge = bx - 70 * s;
    } else if (i.kind == Kind::Choice) {
        const std::wstring o = i.options.empty() ? L"" : i.options[std::clamp(int(*i.pick), 0, int(i.options.size()) - 1)]; const float tw = c.width(o, Body), a = 14 * s;
        c.text(L"\u203A", Body, R(right - a, y, a, kRow * s), dim, DWRITE_TEXT_ALIGNMENT_TRAILING); c.text(o, Body, R(right - a - tw - 4 * s, y, tw + 4 * s, kRow * s), fg); c.text(L"\u2039", Body, R(right - 2 * a - tw - 6 * s, y, a, kRow * s), dim); edge = right - 2 * a - tw - 10 * s;
    } else {
        if (i.kind == Kind::Link) { const float a = 14 * s; c.text(L"\u203A", Body, R(right - a, y, a, kRow * s), dim, DWRITE_TEXT_ALIGNMENT_TRAILING); edge -= a + 6 * s; }
        if (!v.empty()) { const float tw = std::min(c.width(v, i.kind == Kind::Info ? Strong : Small) + 2 * s, w * 0.62f); c.text(v, i.kind == Kind::Info ? Strong : Body, R(edge - tw - 24 * s, y, tw + 24 * s, kRow * s), i.kind == Kind::Info ? fg : dim, DWRITE_TEXT_ALIGNMENT_TRAILING); edge -= tw + 24 * s; }
    }
    c.text(i.label, Body, R(x + tx, y, edge - x - tx - 8 * s, kRow * s), i.kind == Kind::Info ? dim : fg);
}
void drawLists(Surface& c, float s, bool ink) {
    const auto& nav = sections();
    for (size_t k = 0; k < nav.size(); ++k) {
        const bool cur = int(k) == g_section && page().title != L"Search"; const float y = (kList + kRow * k) * s;
        const float g = ink ? 0.f : cur ? 1.f : 0.58f;
        c.icon(kSectionIcon[k], R(20 * s, y, 24 * s, kRow * s), g); c.text(nav[k].title, cur ? Strong : Body, R(54 * s, y, (kNavW - 58) * s, kRow * s), g);
    }
    c.rt->PushAxisAlignedClip(R(kNavW * s, kList * s, kBodyW * s, kRow * (board() ? kBoard : kRows) * s), D2D1_ANTIALIAS_MODE_ALIASED);
    const Page& p = g_pages.back(); const bool listed = g_pages.size() > 1 && !p.items.empty() && p.items[0].kind == Kind::Action && p.title != L"Plugins";
    for (int k = std::max(0, int(g_scroll.at) - 1); k < std::min(count(), int(g_scroll.at) + kRows + 2); ++k) drawRow(c, p.items[k], (kNavW + 8) * s, (kList + kRow * (k - g_scroll.at)) * s, (kBodyW - 16) * s, s, ink, g_armed == k, listed);
    c.rt->PopAxisAlignedClip();
    if (!board()) return;
    const float g = ink ? 0.f : 0.86f, kw = (kBodyW - 16) / 10; auto cell = [&](int col, int n, int r) { return R((kNavW + 8 + kw * col) * s, (kList + kRow * (kBoard + r)) * s, kw * n * s, kRow * s); };
    for (int r = 0; r < 4; ++r) for (int k = 0; k < 10; ++k) c.text(std::wstring(1, kKeys[r][k]), Strong, cell(k, 1, r), g, DWRITE_TEXT_ALIGNMENT_CENTER);
    c.text(L"Space", Body, cell(0, 4, 4), g, DWRITE_TEXT_ALIGNMENT_CENTER); c.text(L"Delete", Body, cell(4, 3, 4), g, DWRITE_TEXT_ALIGNMENT_CENTER); c.text(L"Done", Strong, cell(7, 3, 4), g, DWRITE_TEXT_ALIGNMENT_CENTER);
}
void drawButtons(Surface& c, float x, float mid, float s, std::initializer_list<std::pair<uint32_t, const wchar_t*>> l) {   // 0-width text: the next button belongs to the same hint
    for (auto& [b, t] : l) { x += c.button(b, x, mid, 0.86f, 0.035f) + 6 * s; if (!*t) { x -= 2 * s; continue; } const float w = c.width(t, Small); c.text(t, Small, R(x, mid - 10 * s, w + 4 * s, 20 * s), 0.68f); x += w + 10 * s; }
}
bool drawMenu(Surface& c, float s, float dt) {                   // true while something is still moving
    fonts(s); const float hair = std::max(1.f, roundf(s)); bool moving = false; const Page& p = page();
    c.rt->BeginDraw(); c.rt->Clear(D2D1::ColorF(0, 0, 0, 0)); c.round(R(0, 0, kPanelW * s, kPanelH * s), 16 * s, 0.035f, g_th.opacity / 100.f);
    // wordmark
    float x = kPad * s; const float mw = c.width(L"Di", Mark), vw = c.width(L"VI", Mark), my = 23 * s, mh = 32 * s, gap = 4 * s;
    c.text(L"Di", Mark, R(x, my, mw + 2, mh), 1); x += mw + gap / 2; c.round(R(x, my, vw + 2 * gap, mh), 7 * s, kMark); c.text(L"VI", Mark, R(x + gap, my, vw + 2, mh), kInk); x += vw + 2 * gap + gap / 2; c.text(L"ne", Mark, R(x, my, 60 * s, mh), 1);
    c.fill(R(kNavW * s - hair, 0, hair, kPanelH * s), 0.17f); c.fill(R(kNavW * s, kHead * s - hair, kBodyW * s, hair), 0.17f); c.fill(R(kNavW * s, kEnd * s, kBodyW * s, hair), 0.17f);
    c.ring(R(0, 0, kPanelW * s, kPanelH * s), 16 * s, 0.24f, hair);
    // heading, or what is being typed
    const auto head = R((kNavW + kPad) * s, 23 * s, (kBodyW - kPad * 2) * s, 32 * s);
    if (g_mode != Mode::Browse) {
        const std::wstring ghost = g_mode == Mode::Search ? L"Search everything" : g_mode == Mode::Key ? L"Press a key" : g_prompt; const float tw = g_typed.empty() ? 0 : c.width(g_typed, Title), shift = std::min(0.f, head.right - head.left - 6 * s - tw);
        c.rt->PushAxisAlignedClip(head, D2D1_ANTIALIAS_MODE_ALIASED);
        if (g_typed.empty()) c.text(ghost, Title, R(head.left + 8 * s, head.top, 420 * s, 32 * s), 0.42f); else c.text(g_typed, Title, R(head.left + shift, head.top, tw + 20 * s, 32 * s), 1);
        if (fmod(nowSec(), 1.0) < 0.55) c.fill(R(head.left + shift + tw + 2 * s, head.top + 3 * s, 2 * s, 26 * s), 1);
        c.rt->PopAxisAlignedClip();
    } else {
        std::wstring pos = !g_inNav && count() > kRows ? std::to_wstring(p.sel + 1) + L" of " + std::to_wstring(count()) : L"";
        c.text(p.title, Title, R(head.left, head.top, (kBodyW - 150) * s, 32 * s), 1); c.text(pos, Small, R(head.right - 100 * s, head.top + 4 * s, 100 * s, 28 * s), 0.55f, DWRITE_TEXT_ALIGNMENT_TRAILING);
    }
    // the block
    moving |= g_scroll.step(p.top, dt); const bool nav = g_inNav, none = !nav && count() == 0;
    const bool keys = board(); float bx = nav ? 8.f : kNavW + 8, bw = nav ? kNavW - 16 : kBodyW - 16, by = kList + kRow * (nav ? float(g_section) : p.sel - p.top);
    if (keys) { const float kw = (kBodyW - 16) / 10; static const int from[] = {0, 4, 7}, span[] = {4, 3, 3}; const bool low = g_kr == 4; bx = kNavW + 8 + kw * (low ? from[wide()] : g_kc); bw = kw * (low ? span[wide()] : 1); by = kList + kRow * (kBoard + g_kr); c.fill(R((kNavW + 8) * s, roundf((kList + kRow * kBoard) * s) - hair, (kBodyW - 16) * s, hair), 0.17f); }
    moving |= g_bx.step(bx, dt); moving |= g_bw.step(bw, dt); moving |= g_by.step(by, dt);
    drawLists(c, s, false);
    if (none) c.text(g_mode == Mode::Search && g_typed.empty() ? L"Vehicles, people, weapons, places and settings" : L"Nothing found", Body, R((kNavW + kPad) * s, kList * s, (kBodyW - 48) * s, kRow * s), 0.55f);
    if (!none || keys) {
        const auto b = R(roundf(g_bx.at * s), roundf(g_by.at * s), roundf(g_bw.at * s), roundf(kRow * s)); c.round(b, 9 * s, kMark); if (g_th.outline) c.ring(b, 9 * s, 0.7f, hair);
        c.rt->PushAxisAlignedClip(b, D2D1_ANTIALIAS_MODE_ALIASED); c.on = true; drawLists(c, s, true); c.on = false; c.rt->PopAxisAlignedClip();
    }
    if (count() > kRows && !keys) { const float h = kRow * kRows * s, t = h * kRows / count(); const float bh = std::max(t, 24 * s); c.round(R((kPanelW - 5.5f) * s, kList * s + (h - bh) * g_scroll.at / float(count() - kRows), 3 * s, bh), 1.5f * s, 0.5f); }
    // footer: help for the selected row, otherwise the keys
    std::wstring hint = !nav && !none && count() ? p.items[p.sel].hint : L"";
    if (g_padMode) for (size_t at; (at = hint.find(L"press Enter")) != std::wstring::npos;) hint.replace(at + 6, 5, g_padSony ? L"Cross" : L"A");
    if (g_padMode) for (size_t at; (at = hint.find(L"press F4")) != std::wstring::npos || (at = hint.find(L"Press F4")) != std::wstring::npos;) hint.replace(at + 6, 2, g_padSony ? L"Square" : L"X");
    if (g_mode == Mode::Browse && !nav && !none && count() && p.items[p.sel].kind != Kind::Info) if (const std::wstring id = rowId(p.items[p.sel]); !id.empty()) if (const int k = shortcuts::keyOf(id)) hint = L"Hotkey: " + shortcuts::keyName(k) + (hint.empty() ? L"" : L".  " + hint);
    const float hx = (kNavW + kPad) * s, hy = (kEnd + kFoot / 2) * s; const bool paged = g_pages.size() > 1 || p.title == L"Search";
    if (keys) { drawButtons(c, hx, hy, s, {{pad::A, L"Type"}, {pad::X, L"Delete"}, {pad::Y, L"Space"}, {pad::B, L"Cancel"}}); hint.clear(); }
    else if (g_mode == Mode::Key) hint = g_padMode ? L"Press it on the keyboard, for " + g_keyName + L"." : L"For " + g_keyName + L". Esc cancels.";
    else if (g_padMode && hint.empty()) drawButtons(c, hx, hy, s, {{pad::A, L"Select"}, {pad::B, nav ? L"Close" : L"Back"}, {pad::Y, L"Search"}, {pad::X, L"Options"}, {pad::L1, L""}, {pad::R1, paged ? L"Page" : L"Section"}});
    else if (g_mode == Mode::Input) { if (hint.empty()) hint = L"Enter to apply, Esc to cancel"; }
    else if (hint.empty()) hint = g_mode == Mode::Search ? L"Enter to use, Esc to leave search" : L"Enter select    Backspace back    Tab search    F4 options";
    c.text(hint, Small, R((kNavW + kPad) * s, (kEnd + 8) * s, (kBodyW - kPad * 2) * s, (kFoot - 16) * s), 0.68f);
    c.rt->EndDraw(); return moving;
}

// ------------------------------------------------------------------ toasts and telemetry
struct Note { std::wstring text; double born; }; std::mutex g_noteLock; std::deque<Note> g_notes;
constexpr double kNoteLife = 3.4;
bool drawNotes(Surface& c, float s, double t) {
    fonts(s); std::deque<Note> n; { std::lock_guard l(g_noteLock); while (!g_notes.empty() && t - g_notes.front().born > kNoteLife) g_notes.pop_front(); n = g_notes; }
    c.rt->BeginDraw(); c.rt->Clear(D2D1::ColorF(0, 0, 0, 0)); float y = 0;
    for (auto it = n.rbegin(); it != n.rend(); ++it) {
        const float age = float(t - it->born), in = 1 - powf(1 - std::min(age / 0.18f, 1.f), 3), out = std::clamp(float(kNoteLife - age) / 0.2f, 0.f, 1.f);
        const float w = std::min(c.width(it->text, Strong) + 34 * s, float(c.w)), vis = w * std::min(in, out), h = 38 * s;
        const auto r = R(c.w - vis, y, vis, h); c.rt->PushAxisAlignedClip(r, D2D1_ANTIALIAS_MODE_ALIASED); c.round(R(c.w - w, y, w, h), 10 * s, kMark); c.text(it->text, Strong, R(c.w - w + 16 * s, y, w - 28 * s, h), kInk); c.rt->PopAxisAlignedClip(); y += (h + 6 * s) * in;
    }
    c.rt->EndDraw(); return !n.empty();
}
void drawTelemetry(Surface& c, float s, const Telemetry& t) {
    fonts(s); c.rt->BeginDraw(); c.rt->Clear(D2D1::ColorF(0, 0, 0, 0)); const float w = float(c.w), hair = std::max(1.f, roundf(s)); c.round(R(0, 0, w, float(c.h)), 14 * s, 0.035f, g_th.opacity * 0.0093f); c.ring(R(0, 0, w, float(c.h)), 14 * s, 0.24f, hair);
    wchar_t b[96]; swprintf_s(b, L"%.0f", t.speed * (optMph ? 2.23694f : 3.6f)); const float bw = c.width(b, Big);
    c.text(b, Big, R(16 * s, 6 * s, bw + 4, 52 * s), 1); c.text(optMph ? L"mph" : L"km/h", Small, R(22 * s + bw, 28 * s, 60 * s, 22 * s), 0.6f);
    static const wchar_t* dir[] = {L"N", L"NW", L"W", L"SW", L"S", L"SE", L"E", L"NE"}; const int d = int(std::lround(t.heading / 0.7853982f)) & 7;
    swprintf_s(b, L"%s   %02d:%02d", dir[d], t.hour, t.minute); c.text(b, Strong, R(w - 140 * s, 20 * s, 124 * s, 24 * s), 1, DWRITE_TEXT_ALIGNMENT_TRAILING);
    c.fill(R(16 * s, 62 * s, w - 32 * s, hair), 0.2f); swprintf_s(b, L"%.1f   %.1f   %.1f", t.x, t.y, t.z); c.text(b, Small, R(16 * s, 68 * s, w - 32 * s, 24 * s), 0.68f); c.rt->EndDraw();
}

// ------------------------------------------------------------------ the picture card
constexpr float kCardW = 400, kCardH = 248;                      // the picture is twice as wide as it is high; its name goes under it
struct Card { std::wstring model, name, more; pics::Shown shown; bool operator==(const Card& o) const { return model == o.model && name == o.name && more == o.more && shown.state == o.shown.state && shown.pic == o.shown.pic; } };
Card g_card; double g_cardAsked = 0;                             // what the card shows now
bool chooseCard() {                                              // the vehicle that is selected; false: no card
    static std::wstring want; const bool on = optPictures && !g_inNav && g_mode != Mode::Input && g_mode != Mode::Key && count() && !page().items[page().sel].picture.empty(); if (!on) { want.clear(); g_card = {}; return false; }
    const Item& i = page().items[page().sel]; if (i.picture != want) { want = i.picture; g_cardAsked = nowSec(); }
    Card c{i.picture, i.label, i.value ? i.value() : L"", pics::get(i.picture)}; if (c.more == c.name) c.more.clear();
    if (c.shown.state != pics::State::Loading || nowSec() - g_cardAsked > 0.4) g_card = std::move(c);   // the last one stays for the moment the next one takes
    return !g_card.model.empty();
}
void drawCard(Surface& c, float s, const Card& k) {
    fonts(s); const float hair = std::max(1.f, roundf(s)), rad = 16 * s; const auto all = R(0, 0, float(c.w), float(c.h)), pic = R(0, 0, float(c.w), kCardW / 2 * s);
    c.rt->BeginDraw(); c.rt->Clear(D2D1::ColorF(0, 0, 0, 0)); c.round(all, rad, 0.035f, g_th.opacity / 100.f); ComPtr<ID2D1Bitmap> b; ComPtr<ID2D1BitmapBrush> br; const auto& p = k.shown.pic;
    if (p && SUCCEEDED(c.rt->CreateBitmap(D2D1::SizeU(p->w, p->h), p->bgra.data(), p->w * 4, D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE)), &b)) && SUCCEEDED(c.rt->CreateBitmapBrush(b.Get(), &br))) {
        const float z = std::max((pic.right - pic.left) / p->w, (pic.bottom - pic.top) / p->h); br->SetTransform(D2D1::Matrix3x2F::Scale(z, z) * D2D1::Matrix3x2F::Translation((pic.right - p->w * z) / 2, (pic.bottom - p->h * z) / 2));
        c.rt->PushAxisAlignedClip(pic, D2D1_ANTIALIAS_MODE_ALIASED); c.rt->FillRoundedRectangle(D2D1::RoundedRect(all, c.curve(all, rad), c.curve(all, rad)), br.Get()); c.rt->PopAxisAlignedClip();
    } else c.text(k.shown.state == pics::State::NoStore ? L"The game's picture file wasn't found" : k.shown.state == pics::State::Loading ? L"Loading" : L"The game has no picture of this one", Small, pic, 0.55f, DWRITE_TEXT_ALIGNMENT_CENTER);
    c.fill(R(0, pic.bottom - hair, float(c.w), hair), 0.17f); const float in = 20 * s, y = pic.bottom, h = c.h - pic.bottom; float right = c.w - in;
    if (!k.more.empty()) { const float w = std::min(c.width(k.more, Small) + 2 * s, 150 * s); c.text(k.more, Small, R(right - w, y, w, h), 0.58f, DWRITE_TEXT_ALIGNMENT_TRAILING); right -= w + 12 * s; }
    c.text(k.name, Strong, R(in, y, right - in, h), 0.93f); c.ring(all, rad, 0.24f, hair); c.rt->EndDraw();
}

// ------------------------------------------------------------------ windows
constexpr UINT kKeyMsg = WM_APP + 1, kWakeMsg = WM_APP + 2, kPadMsg = WM_APP + 3, kHotMsg = WM_APP + 4; constexpr uint32_t kCombo = pad::Left | pad::R1; std::atomic<HWND> g_host{nullptr};
struct Layer {
    HWND hwnd = nullptr; Surface s; bool shown = false;
    void create() { hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"DiVIneOverlay", L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr); }
    void present(int x, int y, BYTE alpha = 255) { POINT p{x, y}, z{0, 0}; SIZE n{s.w, s.h}; BLENDFUNCTION b{AC_SRC_OVER, 0, alpha, AC_SRC_ALPHA}; GdiFlush(); UpdateLayeredWindow(hwnd, nullptr, &p, &n, s.dc, &z, 0, &b, ULW_ALPHA); if (!shown) { ShowWindow(hwnd, SW_SHOWNOACTIVATE); SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); shown = true; } }
    void hide() { if (shown) { ShowWindow(hwnd, SW_HIDE); shown = false; } }
} g_menuLayer, g_noteLayer, g_teleLayer, g_cardLayer;
bool focused() { DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid); return pid == GetCurrentProcessId() || g_testView.right; }
bool gameRect(RECT* r) {                                         // the title's window, only while it has the focus
    if (g_testView.right) { *r = g_testView; return true; }
    const HWND f = GetForegroundWindow(); DWORD pid = 0; GetWindowThreadProcessId(f, &pid); if (!f || pid != GetCurrentProcessId()) return false;
    POINT o{0, 0}; if (!GetClientRect(f, r) || r->right < 640 || r->bottom < 360) return false; ClientToScreen(f, &o); OffsetRect(r, o.x, o.y); return true;
}
bool isMenuKey(int vk) { const int m = optMenuKey; return (vk == VK_F3 && m <= 1) || (vk == VK_INSERT && (m == 0 || m == 2)) || (vk == VK_F11 && m == 3); }
int modsHeld() { if (g_testMods >= 0) return g_testMods; return (GetAsyncKeyState(VK_CONTROL) & 0x8000 ? shortcuts::kCtrl : 0) | (GetAsyncKeyState(VK_SHIFT) & 0x8000 ? shortcuts::kShift : 0); }
bool swallow(const KBDLLHOOKSTRUCT* k, bool down) {              // true: the menu takes this key and the game never sees it
    static bool eaten[256]; if (k->vkCode > 255) return false; const int vk = int(k->vkCode);
    if (!down) { if (eaten[vk]) { eaten[vk] = false; return true; } return false; }
    if (!focused()) return false;
    bool take = false; wchar_t ch = 0;
    if (isMenuKey(vk)) take = !eaten[vk];
    else if (g_menuOpen && g_typing) {
        const bool mod = vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT || vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL || vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU || vk == VK_CAPITAL || vk == VK_LWIN || vk == VK_RWIN;
        const bool alt = (GetAsyncKeyState(VK_LMENU) & 0x8000) != 0;
        if (!mod && !alt) {                                      // Alt+Tab and friends still belong to Windows
            take = true; BYTE ks[256]{}; for (int q : {VK_SHIFT, VK_CONTROL, VK_MENU}) if (GetAsyncKeyState(q) & 0x8000) ks[q] = 0x80; if (GetKeyState(VK_CAPITAL) & 1) ks[VK_CAPITAL] = 1;
            wchar_t b[8]{}; if (ToUnicodeEx(vk, k->scanCode, ks, b, 8, 4, GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), nullptr))) == 1) ch = b[0];
        }
    } else if (g_menuOpen && !(GetAsyncKeyState(VK_LMENU) & 0x8000)) {
        static const int keys[] = {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_BACK, VK_TAB, VK_PRIOR, VK_NEXT, VK_HOME, VK_END, VK_NUMPAD0, VK_NUMPAD2, VK_NUMPAD4, VK_NUMPAD5, VK_NUMPAD6, VK_NUMPAD8, VK_F4};
        take = std::find(std::begin(keys), std::end(keys), vk) != std::end(keys);
    }
    if (!take && !isMenuKey(vk) && !(g_menuOpen && g_typing) && !(GetAsyncKeyState(VK_LMENU) & 0x8000)) if (const int hot = shortcuts::match(vk, modsHeld())) {
        if (!eaten[vk]) { eaten[vk] = true; if (HWND h = g_host) PostMessageW(h, kHotMsg, hot, 0); }   // once per press
        return true;
    }
    if (isMenuKey(vk) && eaten[vk]) return true;                    // auto-repeat of the menu key
    if (!take) return false;
    eaten[vk] = true; if (HWND h = g_host) PostMessageW(h, kKeyMsg, vk, ch | LPARAM(modsHeld()) << 16); return true;
}
LRESULT CALLBACK keyHook(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION && swallow(reinterpret_cast<const KBDLLHOOKSTRUCT*>(l), w == WM_KEYDOWN || w == WM_SYSKEYDOWN)) return 1;
    return CallNextHookEx(nullptr, code, w, l);
}
LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == kPadMsg) { if (w == kCombo) setOpen(!g_menuOpen); else if (g_menuOpen) onPad(uint32_t(w)); return 0; }
    if (m == kKeyMsg) { g_padMode = false; if (isMenuKey(int(w))) setOpen(!g_menuOpen); else if (g_menuOpen) onKey(int(w), wchar_t(l), int(l >> 16)); return 0; }
    if (m == kHotMsg) { runHotkey(int(w)); return 0; }
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcW(h, m, w, l);
}
std::atomic<uint32_t> g_taken{0};                                // pressed for the menu: the game doesn't see these until they are let go
}  // namespace

void captureKey(const std::wstring& id, const std::wstring& name) { g_mode = Mode::Key; g_typing = true; g_typed.clear(); g_keyId = id; g_keyName = name; }
uint32_t padHidden() {
    constexpr uint32_t mine = pad::A | pad::B | pad::X | pad::Y | pad::Up | pad::Down | pad::Left | pad::Right | pad::L1 | pad::R1;
    return g_taken | (g_menuOpen && g_padMode ? mine : 0);
}
void padFeed(const pad::State& s, double t) {                    // pad thread
    using namespace pad; static uint32_t was = 0, held = 0; static double repeat = 0, freeAt[32]{};
    constexpr uint32_t mine = A | B | X | Y | Up | Down | Left | Right | L1 | R1; const uint32_t b = s.buttons, hit = b & ~was; was = b;
    if (!optPad || !s.connected || !focused()) { held = 0; g_taken = 0; return; }
    auto send = [](uint32_t k) { if (HWND h = g_host) PostMessageW(h, kPadMsg, k, 0); };
    uint32_t take = g_taken;
    for (int k = 0; k < 32; ++k) if (take >> k & 1) { if (b >> k & 1) freeAt[k] = t + 0.12; else if (t > freeAt[k]) take &= ~(1u << k); }   // the runner hands presses on a little late
    if (hit & mine && s.connected) g_padSony = s.playstation;
    if ((hit & kCombo) && (b & kCombo) == kCombo) { take |= kCombo; g_padMode = true; held = 0; g_taken = take; for (int k = 0; k < 32; ++k) if (kCombo >> k & 1) freeAt[k] = t + 0.12; send(kCombo); return; }
    if (g_menuOpen && (hit & mine)) {
        g_padMode = true; take |= hit & mine; for (int k = 0; k < 32; ++k) if (hit & mine & (1u << k)) { freeAt[k] = t + 0.12; send(1u << k); held = 1u << k; repeat = t + 0.38; }
    } else if (g_menuOpen && (b & held) && (held & (Up | Down | Left | Right | L1 | R1 | X)) && t >= repeat) { send(held); repeat = t + 0.075; }
    if (!(b & held)) held = 0;
    g_taken = take;
}

void toast(const std::wstring& s) { if (s.empty()) return; logf("toast: %s", narrow(s).c_str()); { std::lock_guard l(g_noteLock); if (!g_notes.empty() && g_notes.back().text == s) g_notes.pop_back(); g_notes.push_back({s, nowSec()}); while (g_notes.size() > 5) g_notes.pop_front(); } if (HWND h = g_host) PostMessageW(h, kWakeMsg, 0, 0); }

void keyThread() {
    HMODULE self = nullptr; GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&keyHook), &self);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);  // Windows waits for this hook on every key press
    if (!SetWindowsHookExW(WH_KEYBOARD_LL, keyHook, self, 0)) logf("keyboard hook failed: %lu", GetLastError());
    MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) DispatchMessageW(&m);
}
void uiThread() {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (!initFactories()) { logf("ui: Direct2D is unavailable"); return; }
    WNDCLASSEXW wc{sizeof wc}; wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"DiVIneOverlay"; RegisterClassExW(&wc);
    g_menuLayer.create(); g_noteLayer.create(); g_teleLayer.create(); g_cardLayer.create(); pics::wake = [] { if (HWND h = g_host) PostMessageW(h, kWakeMsg, 0, 0); }; g_host = g_menuLayer.hwnd;
    if (!g_menuLayer.hwnd) { logf("ui: window creation failed: %lu", GetLastError()); return; }
    bool greeted = false; double last = nowSec(); Card drawn; theme::Colours drawnWith;
    for (;;) {
        MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        const double t = nowSec(); const float dt = std::min(float(t - last), 0.05f); last = t; RECT r; const bool view = gameRect(&r); bool busy = false; int nap = 250;
        if (view && !greeted && game::state == game::State::Running) { greeted = true; toast(std::wstring(L"DiVIne is ready. Press ") + (optMenuKey == 2 ? L"Insert" : optMenuKey == 3 ? L"F11" : L"F3") + (optPad && pad::now().connected ? L" or D-pad left + R1" : L"")); }
        if (g_dirtyOptions && t - g_dirtyOptions > 1) { g_dirtyOptions = 0; saveOptions(); }
        const float s = view ? std::clamp((r.bottom - r.top) / 1080.f * optScale, 0.5f, 3.f) : 1; const int gap = int(40 * s);
        theme::frame();
        if (view && g_menuOpen) {
            if (g_mode != Mode::Input && t - g_built > 0.25) rebuild();
            if (g_mode == Mode::Browse && !g_inNav && count() && page().items[page().sel].hover) page().items[page().sel].hover();
            g_th = theme::now();
            const float fit = std::min(s, (r.bottom - r.top - 32) / kPanelH);
            if (g_menuLayer.s.size(int(ceilf(kPanelW * fit)), int(ceilf(kPanelH * fit)))) {
                busy |= drawMenu(g_menuLayer.s, fit, dt); const float in = std::min(1.f, float(t - g_openedAt) / 0.12f); busy |= in < 1;
                g_menuLayer.present(optSide ? r.right - gap - g_menuLayer.s.w : r.left + gap, r.top + std::min(gap, int(r.bottom - r.top - g_menuLayer.s.h) / 2), BYTE(255 * in));
                const int cw = int(ceilf(kCardW * fit)), ch = int(ceilf(kCardH * fit)), next = int(12 * fit), cx = optSide ? r.right - gap - g_menuLayer.s.w - next - cw : r.left + gap + g_menuLayer.s.w + next;
                if (chooseCard() && cx >= r.left && cx + cw <= r.right) {
                    const bool same = drawn == g_card && drawnWith == g_th && g_cardLayer.s.w == cw && g_cardLayer.s.h == ch && g_cardLayer.shown;
                    if (g_cardLayer.s.size(cw, ch)) { if (!same) { drawCard(g_cardLayer.s, fit, g_card); drawn = g_card; drawnWith = g_th; } g_cardLayer.present(cx, r.top + std::min(gap, int(r.bottom - r.top - g_menuLayer.s.h) / 2), BYTE(255 * in)); }
                } else g_cardLayer.hide();
            }
            nap = 60;
        } else { g_th = theme::now(); g_menuLayer.hide(); g_cardLayer.hide(); }
        bool notes; { std::lock_guard l(g_noteLock); notes = !g_notes.empty(); }
        if (view && notes && g_noteLayer.s.size(int(520 * s), int(230 * s))) { const bool left = g_menuOpen && optSide; busy |= drawNotes(g_noteLayer.s, s, t); g_noteLayer.present(left ? r.left + gap : r.right - gap - g_noteLayer.s.w, r.top + gap); nap = std::min(nap, 30); } else g_noteLayer.hide();
        const Telemetry tele = telemetry();
        if (view && optTelemetry && tele.valid && g_teleLayer.s.size(int(260 * s), int(100 * s))) { drawTelemetry(g_teleLayer.s, s, tele); g_teleLayer.present(r.right - gap - g_teleLayer.s.w, r.bottom - gap - g_teleLayer.s.h); nap = std::min(nap, 100); } else g_teleLayer.hide();
        MsgWaitForMultipleObjects(0, nullptr, FALSE, busy ? 7 : nap, QS_ALLINPUT);
    }
}
Page g_testPage; bool g_useTestPage = false;
bool uiSnapshotPage(const std::wstring& png, int section, const std::wstring& title, std::function<Items()> build, int sel) {
    g_testPage = {title, std::move(build)}; g_testPage.sel = sel; g_useTestPage = true; const bool ok = uiSnapshot(png, section, 0, L"", 0); g_useTestPage = false; return ok;
}
Card g_testCard; bool g_useTestCard = false;
bool uiSnapshotCard(const std::wstring& png, const std::wstring& model, const std::wstring& name, const std::wstring& more, pics::Shown shown) {
    g_testCard = {model, name, more, std::move(shown)}; g_useTestCard = true; const bool ok = uiSnapshot(png, 0, -1, L"", 0); g_useTestCard = false; g_testCard = {}; return ok;
}
bool uiSnapshot(const std::wstring& png, int section, int row, const std::wstring& typed, int depth) {
    if (!initFactories()) return false;
    const float s = 4 / 3.f; Surface c; if (!c.size(int(ceilf(kPanelW * s)), int(ceilf(kPanelH * s)))) return false;
    g_mode = Mode::Browse; g_inNav = row < 0; openSection(section); g_bx.fresh = g_by.fresh = g_bw.fresh = true;
    if (row >= 0) { page().sel = row; clampSel(); }
    for (int d = 0; d < depth; ++d) enter();
    g_th = theme::now();
    if (g_useTestPage) { g_pages.push_back(g_testPage); g_scroll.fresh = true; rebuild(); }
    if (!typed.empty()) { startSearch(); for (wchar_t ch : typed) onKey(0, ch); }
    if (row == -2) { for (auto t : {L"God mode on", L"Sit back", L"Couldn't spawn Emerus: timed out"}) toast(t); if (!c.size(int(520 * s), int(230 * s))) return false; drawNotes(c, s, nowSec() + 1); }
    else if (row == -3) { if (!c.size(int(260 * s), int(100 * s))) return false; Telemetry t; t.speed = 48.3f; t.x = -3450.3f; t.y = 5626.2f; t.z = 12.4f; t.heading = 1.6f; t.hour = 7; t.minute = 5; drawTelemetry(c, s, t); }
    else if (g_useTestCard) { if (!c.size(int(ceilf(kCardW * s)), int(ceilf(kCardH * s)))) return false; drawCard(c, s, g_testCard); }
    else drawMenu(c, s, 0.016f);
    ComPtr<IWICImagingFactory> f; ComPtr<IWICBitmap> b; ComPtr<IWICStream> st; ComPtr<IWICBitmapEncoder> e; ComPtr<IWICBitmapFrameEncode> fr; WICPixelFormatGUID pf = GUID_WICPixelFormat32bppBGRA;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) || FAILED(f->CreateBitmapFromMemory(c.w, c.h, GUID_WICPixelFormat32bppPBGRA, c.w * 4, c.w * c.h * 4, static_cast<BYTE*>(c.bits), &b))) return false;
    f->CreateStream(&st); if (FAILED(st->InitializeFromFilename(png.c_str(), GENERIC_WRITE))) return false;
    f->CreateEncoder(GUID_ContainerFormatPng, nullptr, &e); e->Initialize(st.Get(), WICBitmapEncoderNoCache); e->CreateNewFrame(&fr, nullptr); fr->Initialize(nullptr); fr->SetSize(c.w, c.h); fr->SetPixelFormat(&pf);
    ComPtr<IWICFormatConverter> cv; f->CreateFormatConverter(&cv); cv->Initialize(b.Get(), pf, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom);
    return SUCCEEDED(fr->WriteSource(cv.Get(), nullptr)) && SUCCEEDED(fr->Commit()) && SUCCEEDED(e->Commit());
}
void uiTestPadMode(bool on, bool sony) { g_padMode = on; g_padSony = sony; }
bool uiTestKey(int vk) {                                         // presses and releases a key through the hook's own decision code
    KBDLLHOOKSTRUCT k{}; k.vkCode = vk; k.scanCode = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC); const bool eat = swallow(&k, true); swallow(&k, false); return eat;
}
