// Loads the finished DiVIne.asi the way a runner does (before the game is mapped), then maps the game image and watches the log.
#include <windows.h>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
int wmain(int argc, wchar_t** argv) {
    if (argc < 3) return 2; const std::wstring asi = argv[1]; const std::wstring log = asi.substr(0, asi.find_last_of(L"\\/")) + L"\\DiVIne\\DiVIne.log";
    HMODULE m = LoadLibraryW(asi.c_str()); printf("%s  DiVIne.asi loads (error %lu)\n", m ? "PASS" : "FAIL", m ? 0 : GetLastError()); if (!m) return 1;
    Sleep(1200); LoadLibraryW(asi.c_str()); LoadLibraryExW(argv[2], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    std::string s; for (int i = 0; i < 100; ++i) { Sleep(250); std::ifstream f(log); s.assign(std::istreambuf_iterator<char>(f), {}); if (s.find("script hook") != std::string::npos) break; }
    int bad = 0; for (const char* w : {"catalogue: 327 vehicles", "plugin loaded: sample.asi", "plugin: hello from sample", "plugin failed: broken.asi", "game image at", "handlers indexed", "script hook installed"}) { const bool ok = s.find(w) != std::string::npos; bad += !ok; printf("%s  log says \"%s\"\n", ok ? "PASS" : "FAIL", w); }
    puts(s.c_str()); fflush(stdout); TerminateProcess(GetCurrentProcess(), bad);
}
