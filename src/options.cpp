#include "menu.h"
#include "game.h"
#include "paths.h"
#include <cstdio>
#include <fstream>
#include <map>
#include <mutex>

static std::vector<OptBase*>& all() { static std::vector<OptBase*> v; return v; }
OptBase::OptBase(const char* k) : key(k) { all().push_back(this); }
std::string OptB::get() const { return load() ? "1" : "0"; }
void OptB::set(const std::string& s) { store(s == "1"); }
std::string OptI::get() const { return std::to_string(load()); }
void OptI::set(const std::string& s) { store(atoi(s.c_str())); }
std::string OptF::get() const { char b[32]; snprintf(b, sizeof b, "%g", load()); return b; }
void OptF::set(const std::string& s) { store(float(atof(s.c_str()))); }

void loadOptions() {
    std::ifstream f(g_data + L"\\DiVIne.ini"); std::map<std::string, std::string> kv;
    for (std::string l; std::getline(f, l);) if (const size_t e = l.find('='); e != std::string::npos) kv[l.substr(0, e)] = l.substr(e + 1);
    for (OptBase* o : all()) if (auto it = kv.find(o->key); it != kv.end()) o->set(it->second);
}
void saveOptions() {
    static std::mutex m; std::lock_guard l(m);
    const std::wstring path = g_data + L"\\DiVIne.ini", tmp = path + L".tmp";
    { std::ofstream f(tmp, std::ios::trunc); f << "; DiVIne settings\n"; for (OptBase* o : all()) f << o->key << '=' << o->get() << '\n'; if (!f) return; }
    MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}
