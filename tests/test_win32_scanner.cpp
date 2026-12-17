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

    std::cout << "All test_win32_scanner assertions passed!\n";
    return 0;
}
