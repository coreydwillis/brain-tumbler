#include "adapter/win32_scanner.h"

#include <cassert>
#include <cstdio>
#include <cstring>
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
        out << "[multiplayer]\nmode = host\n\n"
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
    assert(offsets.detected_build == "ini-override");
    assert(offsets.script_vm_singleton == 0x008A1234);
    assert(offsets.lua_state_member_offset == 0x218);
    assert(offsets.lua_dostring == 0x00501000);
    assert(offsets.lua_type == 0x00501600);

    // 3. Test Steam Windows Psychonauts.exe image auto-detection (default base 0x00400000)
    std::vector<std::uint8_t> fake_img(0x00380000u, 0xCC);
    auto write_prologue_at = [](std::vector<std::uint8_t>& buf, std::size_t off) {
        buf[off] = 0x55;     // push ebp
        buf[off + 1] = 0x8B; // mov ebp, esp
        buf[off + 2] = 0xEC;
    };
    write_prologue_at(fake_img, 0x001bbaf0u); // LoadNewLevel_impl
    write_prologue_at(fake_img, 0x002aef20u); // lua_gettop
    write_prologue_at(fake_img, 0x002aef40u); // lua_settop
    write_prologue_at(fake_img, 0x002af080u); // lua_type
    write_prologue_at(fake_img, 0x002af380u); // lua_tonumber
    write_prologue_at(fake_img, 0x002af410u); // lua_tostring
    write_prologue_at(fake_img, 0x002af8c0u); // lua_getglobal
    write_prologue_at(fake_img, 0x002b0ca0u); // lua_dostring
    // Embed `mov eax, [0x00741234]` inside LoadNewLevel_impl
    const std::size_t lnl = 0x001bbaf0u;
    fake_img[lnl + 10] = 0xA1;
    fake_img[lnl + 11] = 0x34;
    fake_img[lnl + 12] = 0x12;
    fake_img[lnl + 13] = 0x74;
    fake_img[lnl + 14] = 0x00;

    Win32LuaOffsets steam = detect_win32_offsets_in_image(fake_img.data(), 0x00400000u, fake_img.size());
    assert(steam.is_complete());
    assert(steam.detected_build == "steam-v2011");
    assert(steam.script_vm_singleton == 0x00741234u);
    assert(steam.lua_state_member_offset == 0x9a3cu);
    assert(steam.lua_dostring == 0x006b0ca0u);

    // 4. Test ASLR-relocated Steam Windows image at base 0x01200000
    std::vector<std::uint8_t> aslr_img = fake_img;
    // Relocate `mov eax, [0x01541234]` inside LoadNewLevel_impl
    aslr_img[lnl + 11] = 0x34;
    aslr_img[lnl + 12] = 0x12;
    aslr_img[lnl + 13] = 0x54;
    aslr_img[lnl + 14] = 0x01;
    Win32LuaOffsets aslr = detect_win32_offsets_in_image(aslr_img.data(), 0x01200000u, aslr_img.size());
    assert(aslr.is_complete());
    assert(aslr.detected_build == "steam-v2011");
    assert(aslr.script_vm_singleton == 0x01541234u);
    assert(aslr.lua_dostring == 0x014b0ca0u);

    // 5. Test GOG / Shifted Windows Psychonauts.exe auto-detection (non-Steam offsets + string xrefs)
    std::vector<std::uint8_t> gog_img(0x00380000u, 0xCC);
    const std::size_t gog_gettop = 0x00294300u; // Shifted from Steam's 0x002aef20
    write_prologue_at(gog_img, gog_gettop);
    // lua_gettop body: mov eax, [ebp+8]; ...; sar eax, 3; pop ebp; ret
    gog_img[gog_gettop + 3] = 0xC1;
    gog_img[gog_gettop + 4] = 0xF8;
    gog_img[gog_gettop + 5] = 0x03;
    gog_img[gog_gettop + 6] = 0x5D;
    gog_img[gog_gettop + 7] = 0xC3;
    write_prologue_at(gog_img, gog_gettop + 0x0020u); // lua_settop
    write_prologue_at(gog_img, gog_gettop + 0x0160u); // lua_type
    write_prologue_at(gog_img, gog_gettop + 0x0460u); // lua_tonumber
    write_prologue_at(gog_img, gog_gettop + 0x04F0u); // lua_tostring
    write_prologue_at(gog_img, gog_gettop + 0x09A0u); // lua_getglobal
    write_prologue_at(gog_img, gog_gettop + 0x1D80u); // lua_dostring
    gog_img[gog_gettop + 0x1D80u + 12] = 0xE8;        // call lua_dobuffer

    // Embed "Mesh preload error: '%s' <%s>" string in .rdata + xref with g_game + bRequirePreload disp
    const std::size_t str_off = 0x00310000u;
    const char* preload_str = "Mesh preload error: '%s' <%s>";
    std::memcpy(gog_img.data() + str_off, preload_str, std::strlen(preload_str) + 1);
    const std::uint32_t str_va = static_cast<std::uint32_t>(0x00400000u + str_off);

    const std::size_t xref_off = 0x00120000u;
    // mov eax, [0x00742800] (g_game)
    gog_img[xref_off - 30] = 0xA1;
    gog_img[xref_off - 29] = 0x00;
    gog_img[xref_off - 28] = 0x28;
    gog_img[xref_off - 27] = 0x74;
    gog_img[xref_off - 26] = 0x00;
    // cmp byte ptr [eax+0x9810], 0 (GameApp::m_prefs.bRequirePreload)
    gog_img[xref_off - 16] = 0x80;
    gog_img[xref_off - 15] = 0xB8;
    gog_img[xref_off - 14] = 0x10;
    gog_img[xref_off - 13] = 0x98;
    gog_img[xref_off - 12] = 0x00;
    gog_img[xref_off - 11] = 0x00;
    gog_img[xref_off - 10] = 0x00;
    // push str_va
    gog_img[xref_off] = 0x68;
    gog_img[xref_off + 1] = static_cast<std::uint8_t>(str_va & 0xFFu);
    gog_img[xref_off + 2] = static_cast<std::uint8_t>((str_va >> 8) & 0xFFu);
    gog_img[xref_off + 3] = static_cast<std::uint8_t>((str_va >> 16) & 0xFFu);
    gog_img[xref_off + 4] = static_cast<std::uint8_t>((str_va >> 24) & 0xFFu);

    Win32LuaOffsets gog = detect_win32_offsets_in_image(gog_img.data(), 0x00400000u, gog_img.size());
    assert(gog.is_complete());
    assert(gog.detected_build == "gog-or-shifted-pe");
    assert(gog.script_vm_singleton == 0x00742800u);
    assert(gog.lua_gettop == 0x00400000u + gog_gettop);
    assert(gog.lua_dostring == 0x00400000u + gog_gettop + 0x1D80u);
    assert(gog.game_app_preload_flag_offset == 0x9810u);

    // 6. Compact 2.2 MB shifted PE image (g_game below +0x280000, mov ebx [imm32], ret at +30)
    std::vector<std::uint8_t> compact_img(0x00230000u, 0xCC);
    const std::size_t cmp_gettop = 0x00180000u;
    write_prologue_at(compact_img, cmp_gettop);
    compact_img[cmp_gettop + 10] = 0xC1;
    compact_img[cmp_gettop + 11] = 0xF8;
    compact_img[cmp_gettop + 12] = 0x03;
    compact_img[cmp_gettop + 30] = 0xC3; // ret at +30 within 32-byte window
    write_prologue_at(compact_img, cmp_gettop + 0x0020u);
    write_prologue_at(compact_img, cmp_gettop + 0x0160u);
    write_prologue_at(compact_img, cmp_gettop + 0x0460u);
    write_prologue_at(compact_img, cmp_gettop + 0x04F0u);
    write_prologue_at(compact_img, cmp_gettop + 0x09A0u);
    write_prologue_at(compact_img, cmp_gettop + 0x1D80u);
    compact_img[cmp_gettop + 0x1D80u + 12] = 0xE8;

    const std::size_t cmp_str_off = 0x00200000u;
    std::memcpy(compact_img.data() + cmp_str_off, preload_str, std::strlen(preload_str) + 1);
    const std::uint32_t cmp_str_va = static_cast<std::uint32_t>(0x00400000u + cmp_str_off);
    const std::size_t cmp_xref = 0x00090000u;
    // mov ebx, [0x00610400] (0x8B 0x1D imm32, inside 2.2 MB image below +0x280000)
    compact_img[cmp_xref - 20] = 0x8B;
    compact_img[cmp_xref - 19] = 0x1D;
    compact_img[cmp_xref - 18] = 0x00;
    compact_img[cmp_xref - 17] = 0x04;
    compact_img[cmp_xref - 16] = 0x61;
    compact_img[cmp_xref - 15] = 0x00;
    compact_img[cmp_xref] = 0x68;
    compact_img[cmp_xref + 1] = static_cast<std::uint8_t>(cmp_str_va & 0xFFu);
    compact_img[cmp_xref + 2] = static_cast<std::uint8_t>((cmp_str_va >> 8) & 0xFFu);
    compact_img[cmp_xref + 3] = static_cast<std::uint8_t>((cmp_str_va >> 16) & 0xFFu);
    compact_img[cmp_xref + 4] = static_cast<std::uint8_t>((cmp_str_va >> 24) & 0xFFu);
    Win32LuaOffsets cmp = detect_win32_offsets_in_image(compact_img.data(), 0x00400000u, compact_img.size());
    assert(cmp.is_complete());
    assert(cmp.script_vm_singleton == 0x00610400u);

    // 7. Non-Psychonauts image must cleanly return incomplete offsets
    std::vector<std::uint8_t> non_steam(0x00380000u, 0x00);
    assert(!detect_win32_offsets_in_image(non_steam.data(), 0x00400000u, non_steam.size()).is_complete());

    // 8. The away-pause box is patched only where its code appears exactly once and opens that message
    const std::vector<std::uint8_t> site = {0x0F, 0xB6, 0x55, 0xFB, 0x85, 0xD2, 0x75, 0x2E, 0x6A, 0x00,
                                            0x6A, 0x00, 0x6A, 0x02, 0x68, 0x40, 0x00, 0x40, 0x00}; // push 0x400040
    std::vector<std::uint8_t> image(0x80, 0x90);
    std::memcpy(image.data() + 1, site.data(), site.size());
    std::memcpy(image.data() + 0x40, "/GLPC025TO/", 12);
    assert(find_away_box_jump(image.data(), image.size(), 0x400000u) == std::size_t{7});
    assert(!find_away_box_jump(image.data(), image.size(), 0x500000u)); // points outside the image
    image[0x41] = 'X';
    assert(!find_away_box_jump(image.data(), image.size(), 0x400000u)); // some other message
    image[0x41] = 'G';
    std::memcpy(image.data() + 0x20, site.data(), site.size());
    assert(!find_away_box_jump(image.data(), image.size(), 0x400000u)); // twice

    std::cout << "All test_win32_scanner assertions passed!\n";
    return 0;
}
