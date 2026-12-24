// What the menu shows, independent of how it is drawn.
#pragma once
#include <atomic>
#include <functional>
#include <string>
#include <vector>

enum class Kind { Action, Toggle, Choice, Slider, Link, Info, Input };
struct Item;
using Items = std::vector<Item>;
struct Item {
    Kind kind = Kind::Action;
    std::wstring label, hint;
    std::atomic<bool>* on = nullptr;
    std::atomic<int>* pick = nullptr; std::vector<std::wstring> options;
    std::atomic<float>* num = nullptr; float lo = 0, hi = 1, step = 0.1f; std::wstring unit; int decimals = 0;
    std::function<void()> act;                                   // Enter: runs on the game's script thread
    std::function<void()> local;                                 // Enter: runs on the menu thread
    std::function<void()> hover;                                 // menu thread, again and again while the row is selected
    std::function<Items()> page;                                 // Link: contents of the next page
    std::function<std::wstring()> value;                         // text on the right
    std::function<void(const std::wstring&)> text;               // Input: what was typed, on the menu thread
    bool confirm = false;                                        // needs Enter twice
    std::wstring id;                                             // for favourites and hotkeys; empty: the path to the row is its id
    std::wstring picture;                                        // a vehicle's model name, or "key:" and a number: its picture shows beside the menu
    wchar_t icon = 0; int rgb = -1;                              // instead of the icon the label would get; a colour swatch wins over both
};
inline Item action(std::wstring l, std::function<void()> f, std::wstring h = L"") { Item i; i.label = l; i.act = f; i.hint = h; return i; }
inline Item link(std::wstring l, std::function<Items()> p, std::wstring h = L"") { Item i; i.kind = Kind::Link; i.label = l; i.page = p; i.hint = h; return i; }
inline Item info(std::wstring l, std::wstring v, std::wstring h = L"") { Item i; i.kind = Kind::Info; i.label = l; i.value = [v] { return v; }; i.hint = h; return i; }
inline Item input(std::wstring l, std::function<void(const std::wstring&)> f, std::wstring h = L"") { Item i; i.kind = Kind::Input; i.label = l; i.text = f; i.hint = h; return i; }
struct Section { std::wstring title; std::function<Items()> build; };
const std::vector<Section>& sections();
Items searchAll(const std::wstring& words);
bool findItem(const std::wstring& id, Item& out);                // menu thread: the row behind a favourite or hotkey, if it is there now

void toast(const std::wstring& text);                            // any thread

struct Telemetry { bool valid = false; float x = 0, y = 0, z = 0, heading = 0, speed = 0; int hour = 0, minute = 0, health = 0, wanted = 0; bool vehicle = false; };
Telemetry telemetry();

// ---- options, kept in DiVIne.ini
struct OptBase { const char* key; explicit OptBase(const char* k); virtual std::string get() const = 0; virtual void set(const std::string&) = 0; };
struct OptB : OptBase, std::atomic<bool> { OptB(const char* k, bool d) : OptBase(k), std::atomic<bool>(d) {} using std::atomic<bool>::operator=; std::string get() const override; void set(const std::string&) override; };
struct OptI : OptBase, std::atomic<int> { OptI(const char* k, int d) : OptBase(k), std::atomic<int>(d) {} using std::atomic<int>::operator=; std::string get() const override; void set(const std::string&) override; };
struct OptF : OptBase, std::atomic<float> { OptF(const char* k, float d) : OptBase(k), std::atomic<float>(d) {} using std::atomic<float>::operator=; std::string get() const override; void set(const std::string&) override; };
void loadOptions(); void saveOptions();

extern OptB optTelemetry, optMph, optPad, optPictures;
extern OptI optMenuKey, optSide;
extern OptF optScale;
extern std::atomic<bool> g_menuOpen, g_typing;                   // read by the script thread so typing never moves the player

void initFeatures();                                             // before game::boot
std::vector<std::wstring> loadedPlugins();
void rescanPlugins();
std::string resourceText(int id);
