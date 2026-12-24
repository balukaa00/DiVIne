// Decodes every vehicle picture in the game's own store, then feeds the decoder damaged data. Build with /fsanitize=address.
#include "../src/ttpf.cpp"
#include <chrono>
#include <fstream>
#include <random>
#include <thread>
static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
int wmain(int argc, wchar_t** argv) {                            // store, vehicles.txt, output folder
    using namespace ttpf; int bad = 0; auto check = [&](bool ok, const char* n) { printf("%s  %s\n", ok ? "PASS" : "FAIL", n); fflush(stdout); bad += !ok; }; std::string why;
    check(!open(L"nowhere\\x.ttpf", &why) && !isOpen(), "a missing store is refused"); check(!open(argv[2], &why) && !isOpen(), "another file is refused"); check(open(argv[1], &why), "the game's store opens");
    std::vector<uint64_t> keys; { std::ifstream f(argv[2]); for (std::string l; std::getline(f, l);) { const size_t a = l.find('|'), b = l.find('|', a + 1); if (b == std::string::npos) continue; const uint64_t k = name64("GRID_SML_L_VEH_" + l.substr(a + 1, b - a - 1)); if (has(k)) keys.push_back(k); } }
    printf("      %zu by their plain names\n", keys.size()); const int cw = 128, ch = 64, per = 18; const int rows = int(keys.size() + per - 1) / per; std::vector<uint32_t> sheet(size_t(cw * per) * ch * rows, 0xFF000000); int good = 0, shape = 0, opaque = 0; double most = 0, sum = 0;
    for (size_t k = 0; k < keys.size(); ++k) { Picture p; const double t = now(); if (!decode(keys[k], &p, 1, &why)) { printf("      %s\n", why.c_str()); continue; } const double d = now() - t; most = std::max(most, d); sum += d; ++good; shape += p.width == 512 && p.height == 256; bool o = true; for (uint32_t v : p.bgra) o &= v >> 24 == 255; opaque += o;
        for (int y = 0; y < ch; ++y) for (int x = 0; x < cw; ++x) sheet[(k / per * ch + y) * size_t(cw * per) + k % per * cw + x] = p.bgra[size_t(y * p.height / ch) * p.width + x * p.width / cw] | 0xFF000000; }
    printf("      %d decoded, %d are 512 x 256, %d opaque; %.1f ms each, %.1f at most (with memory checking)\n", good, shape, opaque, sum * 1000 / std::max(good, 1), most * 1000); check(good == int(keys.size()) && good > 250, "every one decodes");
    { BITMAPFILEHEADER h{0x4D42, DWORD(54 + sheet.size() * 4), 0, 0, 54}; BITMAPINFOHEADER i{40, cw * per, -ch * rows, 1, 32}; std::ofstream f(std::wstring(argv[3]) + L"\\sheet.bmp", std::ios::binary); f.write((char*)&h, 14); f.write((char*)&i, 40); f.write((char*)sheet.data(), sheet.size() * 4); }
    // damaged chunks, straight into the unpackers, and damaged descriptions of textures
    std::vector<std::vector<uint8_t>> raw[2]; std::vector<size_t> out[2];
    for (uint64_t k : keys) { const TexDesc* t = findTex(k); std::vector<Span> sp; const uint64_t v = (uint64_t)(t->d2 & 0x1FFFFF) << 12; if (!locate(g_store, v, v + 4096, &sp, &why)) continue; Chunk c; if (!chunkAt(g_store, sp[0].chunk, &c, &why)) continue; const int w = c.codec == 0x1C ? 0 : c.codec == 0x20 ? 1 : -1; if (w < 0 || raw[w].size() >= 12) continue; std::vector<uint8_t> r((size_t)c.flen); readAt(c.off, r.data(), r.size()); raw[w].push_back(r); out[w].push_back((size_t)c.vlen); }
    printf("      %zu BCPack and %zu zlib chunks to damage\n", raw[0].size(), raw[1].size()); std::atomic<int> tried{0}, refused{0}; const double end = now() + 25;
    auto fuzz = [&](int seed) { std::mt19937 g(seed); std::string e; while (now() < end) { const int w = raw[1].empty() ? 0 : g() % 2; if (raw[w].empty()) continue; const size_t n = g() % raw[w].size(); auto r = raw[w][n]; const int how = g() % 4; if (how == 0) r.resize(g() % r.size()); else for (int k = 1 << g() % 7; k--;) r[how == 1 ? g() % std::min<size_t>(r.size(), 256) : g() % r.size()] = uint8_t(g());
        std::vector<uint8_t> o(out[w][n]); const bool ok = w ? inflateZlib(r.data(), r.size(), o.data(), o.size(), &e) : bcpackBc7(r.data(), r.size(), o.size() / 16, o.data(), &e); ++tried; refused += !ok; } };
    { std::vector<std::thread> t; for (int k = 0; k < 3; ++k) t.emplace_back(fuzz, k + 1); for (auto& x : t) x.join(); } printf("      %d damaged chunks, %d refused\n", tried.load(), refused.load()); check(tried > 500 && refused > tried / 4, "damaged pictures never read or write out of bounds");
    { std::mt19937 g(9); int n = 0, no = 0; const double stop = now() + 12; while (now() < stop) { TexDesc* t = const_cast<TexDesc*>(findTex(keys[g() % keys.size()])); const TexDesc was = *t; uint32_t* d[] = {&t->d0, &t->d1, &t->d2}; for (int k = 1 + g() % 3; k--;) *d[g() % 3] ^= 1u << g() % 32; Picture p; ++n; no += !decode(t->key, &p, 1, &why); *t = was; } printf("      %d wrong descriptions, %d refused\n", n, no); check(n > 100, "nor do wrong descriptions"); }
    for (uint32_t w = 0; w < 1; ++w) { std::vector<uint8_t> px(16); uint32_t b[16]; std::mt19937 g(3); for (int k = 0; k < 2000000; ++k) { for (auto& v : px) v = uint8_t(g()); bc7Block(px.data(), b); bc1Block(px.data(), b); } check(true, "any block of pixels decodes"); }
    printf("%d failed\n", bad); return bad != 0;
}
