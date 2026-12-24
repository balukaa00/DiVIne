#include "store.h"
#include "game.h"
#include "paths.h"
#include <algorithm>
#include <fstream>

struct Book::Lock { SRWLOCK* l; explicit Lock(void** p) : l(reinterpret_cast<SRWLOCK*>(p)) { AcquireSRWLockExclusive(l); } ~Lock() { ReleaseSRWLockExclusive(l); } };
namespace {
std::wstring tidy(std::wstring s) {
    for (auto& c : s) if (c == L'|' || c == L'>' || c < 32) c = L' ';   // | splits the line, > splits a hotkey's path
    while (!s.empty() && s.front() == L' ') s.erase(0, 1); if (s.size() > 40) s.resize(40); while (!s.empty() && s.back() == L' ') s.pop_back(); return s;
}
}
void Book::load() {
    Lock l(&lock_); list_.clear(); const std::wstring path = g_data + L"\\" + file_; std::ifstream f(path, std::ios::binary);
    unread_ = !f && GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;   // there, but it can't be opened: never write over it
    for (std::string s; std::getline(f, s);) { if (!s.empty() && s.back() == '\r') s.pop_back(); const size_t a = s.find('|'); if (a != std::string::npos && a) list_.push_back({widen(s.substr(0, a)), s.substr(a + 1)}); }
}
std::vector<Book::Entry> Book::all() { Lock l(&lock_); return list_; }
bool Book::write(std::vector<Entry> next) {
    if (unread_) return false;
    const std::wstring path = g_data + L"\\" + file_, fresh = path + L".new";
    { std::ofstream f(fresh, std::ios::binary | std::ios::trunc); for (auto& e : next) f << narrow(e.name) << '|' << e.data << "\r\n"; f.flush(); if (!f) return false; }
    if (!MoveFileExW(fresh.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return false;   // the old file stays whole until the new one is
    list_ = std::move(next); return true;
}
std::wstring Book::free(std::wstring name) const {
    auto used = [&](const std::wstring& n) { return std::any_of(list_.begin(), list_.end(), [&](auto& e) { return !_wcsicmp(e.name.c_str(), n.c_str()); }); };
    if (!used(name)) return name; for (int i = 2;; ++i) if (const std::wstring n = name + L" " + std::to_wstring(i); !used(n)) return n;
}
std::wstring Book::add(std::wstring name, const std::wstring& otherwise, const std::string& data) {
    Lock l(&lock_); name = tidy(std::move(name)); if (name.empty()) name = tidy(otherwise); name = free(name); auto n = list_; n.push_back({name, data}); return write(std::move(n)) ? name : std::wstring();
}
bool Book::replace(const std::wstring& name, const std::string& data) { Lock l(&lock_); auto n = list_; for (auto& e : n) if (e.name == name) { e.data = data; return write(std::move(n)); } return false; }
bool Book::rename(const std::wstring& from, std::wstring to) { Lock l(&lock_); to = tidy(std::move(to)); if (to.empty()) return false; if (to == from) return true; auto n = list_; for (auto& e : n) if (e.name == from) { e.name = _wcsicmp(to.c_str(), from.c_str()) ? free(to) : to; return write(std::move(n)); } return false; }
bool Book::erase(const std::wstring& name) { Lock l(&lock_); auto n = list_; return std::erase_if(n, [&](auto& e) { return e.name == name; }) && write(std::move(n)); }

Items bookPage(const BookPage& p) {
    Items o; { Item s = input(p.save, p.onSave, p.saveHint); s.icon = 0xE74E; o.push_back(s); }
    const auto all = p.book->all(); if (all.empty()) { o.push_back(info(p.none, L"")); return o; }
    for (auto& e : all) { Item i = action(e.name, [f = p.onUse, e] { f(e); }, p.useHint); i.icon = p.icon; if (p.picture) i.picture = p.picture(e); i.value = [v = p.value(e)] { return v; }; o.push_back(i); }
    Item change = link(L"Rename, replace or delete", [p] {
        Items l; for (auto& e : p.book->all()) { Item i = link(e.name, [p, name = e.name] {
            const auto now = p.book->all(); if (std::none_of(now.begin(), now.end(), [&](auto& x) { return x.name == name; })) return Items{info(L"It isn't here any more", L"")};
            Item re = action(p.replace, [f = p.onReplace, name] { f(name); }); re.confirm = true; re.icon = 0xE72C;
            Item na = input(L"Rename\u2026", [b = p.book, name](const std::wstring& t) { toast(b->rename(name, t) ? L"Renamed" : L"Couldn't rename it"); }); na.icon = 0xE70F;
            Item de = action(L"Delete", {}); de.confirm = true; de.icon = 0xE74D; de.local = [b = p.book, name] { toast(b->erase(name) ? L"Deleted" : L"Couldn't delete it"); };
            return Items{na, re, de}; }); i.icon = p.icon; l.push_back(i); }
        if (l.empty()) l.push_back(info(p.none, L"")); return l; });
    change.icon = 0xE70F; o.push_back(change); return o;
}
