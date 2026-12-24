// Logging, time and text helpers.
#include "game.h"
#include "paths.h"
#include <cstdarg>
#include <cstdio>
#include <mutex>

std::wstring g_dir, g_data;                                      // folder of the .asi, and its DiVIne\ data folder

void logf(const char* fmt, ...) {
    static std::mutex lock; static FILE* file = nullptr; static double last = 0; static int burst = 0;
    char line[1024]; va_list a; va_start(a, fmt); vsnprintf(line, sizeof line, fmt, a); va_end(a);
    std::lock_guard l(lock);
    const double t = nowSec();
    if (t - last > 1) { last = t; burst = 0; }
    if (++burst > 200) return;                                   // a runaway message must not fill the disk
    if (!file && !g_data.empty()) file = _wfsopen((g_data + L"\\DiVIne.log").c_str(), L"w", _SH_DENYWR);
    if (file) { fprintf(file, "[%9.2f] %s\n", t, line); fflush(file); }
}
double nowSec() {
    static const double freq = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return double(f.QuadPart); }();
    static const i64 zero = [] { LARGE_INTEGER c; QueryPerformanceCounter(&c); return c.QuadPart; }();
    LARGE_INTEGER c; QueryPerformanceCounter(&c); return double(c.QuadPart - zero) / freq + 0.001;
}
std::wstring widen(const std::string& s) {
    std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0), 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), int(w.size())); return w;
}
std::string narrow(const std::wstring& w) {
    std::string s(WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr), 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), int(s.size()), nullptr, nullptr); return s;
}
