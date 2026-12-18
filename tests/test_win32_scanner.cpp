#include "adapter/win32_scanner.h"

#include <cassert>
#include <cstdio>
#include <fstream>
#include <iostream>

int main() {
    using namespace psycoop;

    // 1. Test masked byte-pattern scanner
    const std::uint8_t sample[] = {
        0x90, 0x90, 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10, 0xE8, 0x12, 0x34, 0x56, 0x78, 0xC3
    };
    auto hit = find_byte_pattern(sample, sizeof(sample), "55 8B EC ?? ?? 10 E8");
    assert(hit.has_value() && *hit == 2);

    auto miss = find_byte_pattern(sample, sizeof(sample), "55 8B EC FF");
    assert(!miss.has_value());

    auto bad = find_byte_pattern(sample, sizeof(sample), "55 ZZ");
    assert(!bad.has_value());

    // 2. Test [win32_offsets] INI loader
    const std::string tmp_ini = "test_win32_offsets_tmp.ini";
    {
        std::ofstream out(tmp_ini);
        out << "[psycoopdx]\nmode = host\n\n"
            << "[win32_offsets]\n"
            << "script_vm_singleton = 0x008A1234\n"
            << "lua_state_member_offset = 0x218\n"
            << "lua_dostring = 0x00501000\n"
            << "lua_getglobal = 0x00501100\n"
            << "lua_gettop = 0x00501200\n"
            << "lua_settop = 0x00501300\n"
            << "lua_tonumber = 0x00501400\n"
            << "lua_tostring = 0x00501500\n"
            << "lua_type = 0x00501600\n";
    }

    Win32LuaOffsets offsets = load_win32_offsets(tmp_ini);
    std::remove(tmp_ini.c_str());

    assert(offsets.is_complete());
    assert(offsets.script_vm_singleton == 0x008A1234);
    assert(offsets.lua_state_member_offset == 0x218);
    assert(offsets.lua_dostring == 0x00501000);
    assert(offsets.lua_type == 0x00501600);

    // 3. Test Steam Windows Psychonauts.exe image auto-detection
    std::vector<std::uint8_t> fake_img(0x00380000u, 0xCC);
    auto write_prologue = [&](std::uintptr_t va) {
        const std::size_t off = va - 0x00400000u;
        fake_img[off] = 0x55;     // push ebp
        fake_img[off + 1] = 0x8B; // mov ebp, esp
        fake_img[off + 2] = 0xEC;
    };
    write_prologue(0x005bbaf0u); // LoadNewLevel_impl
    write_prologue(0x006aef20u); // lua_gettop
    write_prologue(0x006aef40u); // lua_settop
    write_prologue(0x006af080u); // lua_type
    write_prologue(0x006af380u); // lua_tonumber
    write_prologue(0x006af410u); // lua_tostring
    write_prologue(0x006af8c0u); // lua_getglobal
    write_prologue(0x006b0ca0u); // lua_dostring
    // Embed `mov eax, [0x00741234]` inside LoadNewLevel_impl
    const std::size_t lnl = 0x005bbaf0u - 0x00400000u;
    fake_img[lnl + 10] = 0xA1;
    fake_img[lnl + 11] = 0x34;
    fake_img[lnl + 12] = 0x12;
    fake_img[lnl + 13] = 0x74;
    fake_img[lnl + 14] = 0x00;

    Win32LuaOffsets steam = detect_steam_win32_offsets_in_image(fake_img.data(), 0x00400000u, fake_img.size());
    assert(steam.is_complete());
    assert(steam.script_vm_singleton == 0x00741234u);
    assert(steam.lua_state_member_offset == 0x9a3cu);
    assert(steam.lua_dostring == 0x006b0ca0u);

    // Non-Steam image must cleanly return incomplete offsets
    std::vector<std::uint8_t> non_steam(0x00380000u, 0x00);
    assert(!detect_steam_win32_offsets_in_image(non_steam.data(), 0x00400000u, non_steam.size()).is_complete());

    std::cout << "All test_win32_scanner assertions passed!\n";
    return 0;
}
