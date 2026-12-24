// The game's own studio pictures of its vehicles, read from its texture store and decoded in memory. Nothing is written.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace pics {
enum class State { Loading, Ready, None, NoStore };              // None: the game has no picture of it; NoStore: its picture file wasn't found
struct Picture { int w = 0, h = 0; std::vector<uint32_t> bgra; };
struct Shown { State state = State::Loading; std::shared_ptr<const Picture> pic; };
void init(std::vector<std::pair<uint64_t, std::wstring>> models);   // each vehicle's model key and name
std::wstring nameOf(uint64_t key);                               // empty when it isn't one of them
Shown get(const std::wstring& model);                            // menu thread, never waits: asks a thread of its own, which calls wake when it's done
extern void (*wake)();
extern std::wstring testStore;                                   // tests: the store to read, whatever is found
}
