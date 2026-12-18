#pragma once

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace psycoop {

// Clean-room masked byte-pattern scanner (e.g., "55 8B EC ?? ?? E8")
// Used by Win32Adapter to locate EScriptVM / Lua 4.0 C API functions in Psychonauts.exe.
inline std::optional<std::size_t> find_byte_pattern(const std::uint8_t* data,
                                                    std::size_t data_len,
                                                    const std::string& pattern) {
    if (!data || data_len == 0 || pattern.empty()) {
        return std::nullopt;
    }

    std::vector<int> tokens; // -1 = wildcard, 0..255 = exact byte
    std::istringstream iss(pattern);
    std::string tok;
    while (iss >> tok) {
        if (tok == "?" || tok == "??") {
            tokens.push_back(-1);
        } else {
            char* end = nullptr;
            unsigned long val = std::strtoul(tok.c_str(), &end, 16);
            if (!end || *end != '\0' || val > 0xFF) {
                return std::nullopt;
            }
            tokens.push_back(static_cast<int>(val));
        }
    }

    if (tokens.empty() || tokens.size() > data_len) {
        return std::nullopt;
    }

    const std::size_t limit = data_len - tokens.size();
    for (std::size_t i = 0; i <= limit; ++i) {
        bool matched = true;
        for (std::size_t j = 0; j < tokens.size(); ++j) {
            if (tokens[j] != -1 && data[i + j] != static_cast<std::uint8_t>(tokens[j])) {
                matched = false;
                break;
            }
        }
        if (matched) {
            return i;
        }
    }
    return std::nullopt;
}

// Optional explicit Windows Psychonauts.exe virtual addresses from [win32_offsets] in psycoopdx.ini
// Allows immediate testing across Steam / GOG Windows builds as psychonauts-decomp matches more symbols.
struct Win32LuaOffsets {
    std::uintptr_t script_vm_singleton = 0;
    std::uintptr_t lua_state_member_offset = 0x218;
    std::uintptr_t game_app_preload_flag_offset = 0; // Optional GameApp + m_prefs + bRequirePreload offset
    std::uintptr_t lua_dostring = 0;
    std::uintptr_t lua_getglobal = 0;
    std::uintptr_t lua_gettop = 0;
    std::uintptr_t lua_settop = 0;
    std::uintptr_t lua_tonumber = 0;
    std::uintptr_t lua_tostring = 0;
    std::uintptr_t lua_type = 0;

    bool is_complete() const {
        return script_vm_singleton != 0 &&
               lua_dostring != 0 &&
               lua_getglobal != 0 &&
               lua_gettop != 0 &&
               lua_settop != 0 &&
               lua_tonumber != 0 &&
               lua_tostring != 0 &&
               lua_type != 0;
    }
};

inline std::uintptr_t parse_hex_addr(const std::string& s) {
    if (s.empty()) return 0;
    char* end = nullptr;
    unsigned long long val = std::strtoull(s.c_str(), &end, 0);
    return (end && *end == '\0') ? static_cast<std::uintptr_t>(val) : 0;
}

inline Win32LuaOffsets load_win32_offsets(const std::string& ini_path = "psycoopdx.ini") {
    Win32LuaOffsets out{};
    std::ifstream in(ini_path);
    if (!in.is_open()) return out;

    bool in_section = false;
    std::string line;
    while (std::getline(in, line)) {
        const auto start = line.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) continue;
        const auto end = line.find_last_not_of(" \t\r\n");
        line = line.substr(start, end - start + 1);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;

        if (line.front() == '[' && line.back() == ']') {
            in_section = (line == "[win32_offsets]");
            continue;
        }
        if (!in_section) continue;

        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq);
        std::string val = line.substr(eq + 1);
        auto trim = [](std::string& s) {
            const auto a = s.find_first_not_of(" \t");
            const auto b = s.find_last_not_of(" \t");
            s = (a == std::string::npos) ? "" : s.substr(a, b - a + 1);
        };
        trim(key);
        trim(val);

        const std::uintptr_t addr = parse_hex_addr(val);
        if (key == "script_vm_singleton") out.script_vm_singleton = addr;
        else if (key == "lua_state_member_offset" && addr != 0) out.lua_state_member_offset = addr;
        else if (key == "lua_dostring") out.lua_dostring = addr;
        else if (key == "lua_getglobal") out.lua_getglobal = addr;
        else if (key == "lua_gettop") out.lua_gettop = addr;
        else if (key == "lua_settop") out.lua_settop = addr;
        else if (key == "lua_tonumber") out.lua_tonumber = addr;
        else if (key == "lua_tostring") out.lua_tostring = addr;
        else if (key == "lua_type") out.lua_type = addr;
        else if (key == "game_app_preload_flag_offset") out.game_app_preload_flag_offset = addr;
    }
    return out;
}

// Verified Steam Windows Psychonauts.exe (sha1 21e9b89c80347c8360a8ce4b17ce45e7cd1d4a07)
// factual addresses documented by DrDecki/psychonauts-decomp (engine/functions.csv & engine.h).
// Validates x86 function prologues and extracts g_game from LoadNewLevel_impl safely so
// non-Steam builds are never misidentified.
inline Win32LuaOffsets detect_steam_win32_offsets_in_image(const std::uint8_t* image_bytes,
                                                           std::uintptr_t image_base,
                                                           std::size_t image_size) {
    Win32LuaOffsets out{};
    if (!image_bytes || image_base != 0x00400000u || image_size < 0x00300000u) {
        return out;
    }

    constexpr std::uintptr_t kLoadNewLevelImpl = 0x005bbaf0u;
    constexpr std::uintptr_t kLuaGetTop        = 0x006aef20u;
    constexpr std::uintptr_t kLuaSetTop        = 0x006aef40u;
    constexpr std::uintptr_t kLuaType          = 0x006af080u;
    constexpr std::uintptr_t kLuaToNumber      = 0x006af380u;
    constexpr std::uintptr_t kLuaToString      = 0x006af410u;
    constexpr std::uintptr_t kLuaGetGlobal     = 0x006af8c0u;
    constexpr std::uintptr_t kLuaDoString      = 0x006b0ca0u;
    // GameApp::m_scripts (0x9a34) + EScriptManager::m_L (0x08)
    constexpr std::uintptr_t kGameAppLuaStateOffset = 0x9a3cu;

    auto looks_like_fn = [&](std::uintptr_t va) -> bool {
        if (va < image_base || (va - image_base) + 8 > image_size) return false;
        const std::uint8_t* p = image_bytes + (va - image_base);
        // VC++ 2008 (/Od /Oy): push ebp/mov ebp,esp OR sub esp,imm8 OR mov eax,[esp+4] OR push esi/edi/ebx
        return (p[0] == 0x55 && p[1] == 0x8B && p[2] == 0xEC) ||
               (p[0] == 0x83 && p[1] == 0xEC) ||
               (p[0] == 0x81 && p[1] == 0xEC) ||
               (p[0] == 0x8B && p[1] == 0x44 && p[2] == 0x24) ||
               (p[0] == 0x53 || p[0] == 0x56 || p[0] == 0x57);
    };

    if (!looks_like_fn(kLoadNewLevelImpl) || !looks_like_fn(kLuaGetTop) ||
        !looks_like_fn(kLuaSetTop) || !looks_like_fn(kLuaType) ||
        !looks_like_fn(kLuaToNumber) || !looks_like_fn(kLuaToString) ||
        !looks_like_fn(kLuaGetGlobal) || !looks_like_fn(kLuaDoString)) {
        return out;
    }

    // Extract g_game global pointer from LoadNewLevel_impl (mov eax/ecx/edx, [g_game])
    const std::size_t fn_off = kLoadNewLevelImpl - image_base;
    const std::size_t scan_end = (fn_off + 256 < image_size - 6) ? (fn_off + 256) : (image_size - 6);
    std::uintptr_t found_g_game = 0;
    for (std::size_t i = fn_off; i < scan_end; ++i) {
        std::uint32_t candidate = 0;
        if (image_bytes[i] == 0xA1) { // mov eax, [imm32]
            candidate = static_cast<std::uint32_t>(image_bytes[i + 1]) |
                        (static_cast<std::uint32_t>(image_bytes[i + 2]) << 8) |
                        (static_cast<std::uint32_t>(image_bytes[i + 3]) << 16) |
                        (static_cast<std::uint32_t>(image_bytes[i + 4]) << 24);
        } else if (image_bytes[i] == 0x8B && (image_bytes[i + 1] == 0x0D || image_bytes[i + 1] == 0x15)) {
            // mov ecx/edx, [imm32]
            candidate = static_cast<std::uint32_t>(image_bytes[i + 2]) |
                        (static_cast<std::uint32_t>(image_bytes[i + 3]) << 8) |
                        (static_cast<std::uint32_t>(image_bytes[i + 4]) << 16) |
                        (static_cast<std::uint32_t>(image_bytes[i + 5]) << 24);
        }
        if (candidate >= 0x00700000u && candidate < (image_base + image_size)) {
            found_g_game = static_cast<std::uintptr_t>(candidate);
            break;
        }
    }

    if (found_g_game == 0) {
        return out;
    }

    out.script_vm_singleton = found_g_game;
    out.lua_state_member_offset = kGameAppLuaStateOffset;
    out.lua_gettop = kLuaGetTop;
    out.lua_settop = kLuaSetTop;
    out.lua_type = kLuaType;
    out.lua_tonumber = kLuaToNumber;
    out.lua_tostring = kLuaToString;
    out.lua_getglobal = kLuaGetGlobal;
    out.lua_dostring = kLuaDoString;

    // Locate GameApp::m_prefs.bRequirePreload offset near "Mesh preload error" reference
    constexpr const char kPreloadMsg[] = "Mesh preload error: '%s' <%s>";
    constexpr std::size_t msg_len = sizeof(kPreloadMsg) - 1;
    std::uintptr_t msg_va = 0;
    for (std::size_t i = 0; i + msg_len < image_size; ++i) {
        if (std::memcmp(image_bytes + i, kPreloadMsg, msg_len) == 0) {
            msg_va = image_base + i;
            break;
        }
    }
    if (msg_va != 0) {
        const std::uint8_t push_pat[5] = {
            0x68,
            static_cast<std::uint8_t>(msg_va & 0xFFu),
            static_cast<std::uint8_t>((msg_va >> 8) & 0xFFu),
            static_cast<std::uint8_t>((msg_va >> 16) & 0xFFu),
            static_cast<std::uint8_t>((msg_va >> 24) & 0xFFu),
        };
        for (std::size_t i = 96; i + 5 < image_size; ++i) {
            if (std::memcmp(image_bytes + i, push_pat, 5) == 0) {
                for (std::size_t j = i - 96; j + 7 <= i; ++j) {
                    // Case 1: Inlined GetPrefs: cmp byte ptr [reg+disp32], 0 (80 B8..BF <disp32> 00)
                    // or movzx r32, byte ptr [reg+disp32] (0F B6 80..BF <disp32>)
                    // or test byte ptr [reg+disp32], 1 (F6 80..87 <disp32> 01)
                    // Skip (modrm & 7) == 4 (SIB byte present) so disp32 is never misaligned.
                    std::uint32_t disp = 0;
                    if (image_bytes[j] == 0x80 && image_bytes[j + 1] >= 0xB8 && image_bytes[j + 1] <= 0xBF &&
                        (image_bytes[j + 1] & 7u) != 4u && image_bytes[j + 6] == 0x00) {
                        disp = static_cast<std::uint32_t>(image_bytes[j + 2]) |
                               (static_cast<std::uint32_t>(image_bytes[j + 3]) << 8) |
                               (static_cast<std::uint32_t>(image_bytes[j + 4]) << 16) |
                               (static_cast<std::uint32_t>(image_bytes[j + 5]) << 24);
                    } else if (image_bytes[j] == 0xF6 && image_bytes[j + 1] >= 0x80 && image_bytes[j + 1] <= 0x87 &&
                               (image_bytes[j + 1] & 7u) != 4u && image_bytes[j + 6] == 0x01) {
                        disp = static_cast<std::uint32_t>(image_bytes[j + 2]) |
                               (static_cast<std::uint32_t>(image_bytes[j + 3]) << 8) |
                               (static_cast<std::uint32_t>(image_bytes[j + 4]) << 16) |
                               (static_cast<std::uint32_t>(image_bytes[j + 5]) << 24);
                    } else if (image_bytes[j] == 0x0F && image_bytes[j + 1] == 0xB6 &&
                               image_bytes[j + 2] >= 0x80 && image_bytes[j + 2] <= 0xBF &&
                               (image_bytes[j + 2] & 7u) != 4u) {
                        disp = static_cast<std::uint32_t>(image_bytes[j + 3]) |
                               (static_cast<std::uint32_t>(image_bytes[j + 4]) << 8) |
                               (static_cast<std::uint32_t>(image_bytes[j + 5]) << 16) |
                               (static_cast<std::uint32_t>(image_bytes[j + 6]) << 24);
                    } else if (image_bytes[j] == 0xE8 && j + 12 <= i) {
                        // Case 2: Non-inlined call GameApp::GetPrefs() followed by [eax+0x10] test/cmp
                        const std::int32_t rel = static_cast<std::int32_t>(
                            static_cast<std::uint32_t>(image_bytes[j + 1]) |
                            (static_cast<std::uint32_t>(image_bytes[j + 2]) << 8) |
                            (static_cast<std::uint32_t>(image_bytes[j + 3]) << 16) |
                            (static_cast<std::uint32_t>(image_bytes[j + 4]) << 24));
                        const std::ptrdiff_t target = static_cast<std::ptrdiff_t>(j + 5) + rel;
                        bool tests_off_10 = false;
                        for (std::size_t k = j + 5; k + 3 <= i && k <= j + 20; ++k) {
                            if ((image_bytes[k] == 0x80 && image_bytes[k + 1] == 0x78 && image_bytes[k + 2] == 0x10) ||
                                (image_bytes[k] == 0xF6 && image_bytes[k + 1] == 0x40 && image_bytes[k + 2] == 0x10) ||
                                (image_bytes[k] == 0x0F && image_bytes[k + 1] == 0xB6 && image_bytes[k + 2] == 0x40 &&
                                 k + 3 < i && image_bytes[k + 3] == 0x10)) {
                                tests_off_10 = true;
                                break;
                            }
                        }
                        if (tests_off_10 && target > 0 && static_cast<std::size_t>(target) + 24 < image_size) {
                            // Inspect GameApp::GetPrefs() body for lea eax, [reg+disp32] (8D 80..87 <disp32>)
                            // or add eax, disp32 (05 <disp32>) or add reg, disp32 (81 C0..C7 <disp32>)
                            for (std::size_t t = static_cast<std::size_t>(target); t + 6 <= static_cast<std::size_t>(target) + 24; ++t) {
                                std::uint32_t base_disp = 0;
                                if (image_bytes[t] == 0x8D && image_bytes[t + 1] >= 0x80 && image_bytes[t + 1] <= 0x87 &&
                                    (image_bytes[t + 1] & 7u) != 4u) {
                                    base_disp = static_cast<std::uint32_t>(image_bytes[t + 2]) |
                                                (static_cast<std::uint32_t>(image_bytes[t + 3]) << 8) |
                                                (static_cast<std::uint32_t>(image_bytes[t + 4]) << 16) |
                                                (static_cast<std::uint32_t>(image_bytes[t + 5]) << 24);
                                } else if (image_bytes[t] == 0x05) {
                                    base_disp = static_cast<std::uint32_t>(image_bytes[t + 1]) |
                                                (static_cast<std::uint32_t>(image_bytes[t + 2]) << 8) |
                                                (static_cast<std::uint32_t>(image_bytes[t + 3]) << 16) |
                                                (static_cast<std::uint32_t>(image_bytes[t + 4]) << 24);
                                } else if (image_bytes[t] == 0x81 && image_bytes[t + 1] >= 0xC0 && image_bytes[t + 1] <= 0xC7) {
                                    base_disp = static_cast<std::uint32_t>(image_bytes[t + 2]) |
                                                (static_cast<std::uint32_t>(image_bytes[t + 3]) << 8) |
                                                (static_cast<std::uint32_t>(image_bytes[t + 4]) << 16) |
                                                (static_cast<std::uint32_t>(image_bytes[t + 5]) << 24);
                                }
                                if (base_disp >= 0x6000u && base_disp <= 0xD000u) {
                                    disp = base_disp + 0x10u;
                                    break;
                                }
                            }
                        }
                    }
                    if (disp >= 0x6000u && disp <= 0xD000u) {
                        out.game_app_preload_flag_offset = static_cast<std::uintptr_t>(disp);
                        break;
                    }
                }
                if (out.game_app_preload_flag_offset != 0) break;
            }
        }
    }
    return out;
}

} // namespace psycoop
