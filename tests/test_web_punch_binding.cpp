#include "adapter/web_punch_binding.h"
#include "adapter/win32_web_bindings.h"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>

using namespace psycoop;

struct Bindings {
    std::array<std::array<int, 3>, 21> values{};
    bool writable = true;
    int get_input_binding(int action, int slot) const { return values[action][slot]; }
    bool set_input_binding(int action, int input, int slot) {
        if (!writable) return false;
        if (input) {
            for (auto& row : values) for (int& v : row) if (v == input) v = 0;
        }
        values[action][slot] = input;
        return true;
    }
};

void test_binding() {
    Bindings game;
    game.values[5] = {0x100, 0x110, 0x111};
    game.values[2][0] = 0x30; // B is already used
    const auto before = game.values;
    WebPunchBinding punch;
    assert(punch.enable(game) && punch.key == 'G' && punch.slot == 0);
    assert(game.values[5][0] == 0x22 && game.values[5][1] == 0x110 && game.values[5][2] == 0x111);
    assert(punch.enable(game));
    game.writable = false;
    punch.restore(game);
    assert(punch.slot == 0);
    game.writable = true;
    punch.restore(game);
    assert(punch.slot == -1 && game.values == before);

    game.values[5] = {0x110, 0x111, 0x112};
    assert(!punch.enable(game)); // Never replace a controller binding.
    game.values[5] = {0x100, 0, 0x110};
    for (int input : {0x30, 0x22, 0x23, 0x24, 0x25, 0x26}) {
        const int pos = input == 0x30 ? 2 : input - 0x22 + 6;
        game.values[pos][0] = input;
    }
    assert(!punch.enable(game));
}

void test_scanner() {
    constexpr std::uintptr_t base = 0x400000;
    std::vector<std::uint8_t> image(0x1000);
    const auto put16 = [&](std::size_t at, std::uint16_t v) { std::memcpy(image.data() + at, &v, 2); };
    const auto put32 = [&](std::size_t at, std::uint32_t v) { std::memcpy(image.data() + at, &v, 4); };
    image[0] = 'M'; image[1] = 'Z';
    put32(0x3c, 0x80); put32(0x80, 0x4550); put16(0x86, 1); put16(0x94, 0);
    const std::size_t section = 0x98;
    put32(section + 8, 0x800); put32(section + 12, 0x200); put32(section + 36, 0x20000000);
    constexpr std::uint8_t get[] = {0x55,0x8b,0xec,0x8b,0x45,0x0c,0x6b,0xc0,0x54,0x8b,0x4d,0x08,0x8b,0x84,0x88};
    constexpr std::uint8_t set[] = {0x55,0x8b,0xec,0x83,0xec,0x10,0x83,0x7d,0x0c,0x00,0x75};
    const auto place = [&](std::size_t at) {
        std::memcpy(image.data() + at - 0x180, set, sizeof(set));
        std::memcpy(image.data() + at, get, sizeof(get));
        put32(at + 15, static_cast<std::uint32_t>(base + 0xe00));
        image[at + 19] = 0x5d; image[at + 20] = 0xc3;
    };
    place(0x400);
    auto found = find_win32_input_bindings(image.data(), base, image.size());
    assert(found && found.get == base + 0x400 && found.set == base + 0x280);
    put32(0x400 + 15, 1);
    assert(!find_win32_input_bindings(image.data(), base, image.size()));
    place(0x400); place(0x800);
    assert(!find_win32_input_bindings(image.data(), base, image.size()));
}

int main() {
    test_binding();
    test_scanner();
    std::cout << "test_web_punch_binding: ok\n";
}
