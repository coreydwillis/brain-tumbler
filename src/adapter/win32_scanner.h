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

// Optional explicit Windows Psychonauts.exe virtual addresses from [win32_offsets] in brain-tumbler.ini
// Allows immediate testing across Steam / GOG / Retail Windows builds.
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
    std::string detected_build;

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

inline Win32LuaOffsets load_win32_offsets(const std::string& ini_path = "brain-tumbler.ini") {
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
    if (out.is_complete()) {
        out.detected_build = "ini-override";
    }
    return out;
}

namespace detail {

inline std::uint32_t read_u32_le(const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

inline bool looks_like_msvc_fn(const std::uint8_t* image_bytes,
                               std::uintptr_t image_base,
                               std::size_t image_size,
                               std::uintptr_t va) {
    if (va < image_base || (va - image_base) + 8 > image_size) return false;
    const std::uint8_t* p = image_bytes + (va - image_base);
    // VC++ 2005/2008/2012 (/Od /Oy): push ebp/mov ebp,esp OR sub esp,imm OR mov eax,[esp+4] OR push reg
    return (p[0] == 0x55 && p[1] == 0x8B && p[2] == 0xEC) ||
           (p[0] == 0x83 && p[1] == 0xEC) ||
           (p[0] == 0x81 && p[1] == 0xEC) ||
           (p[0] == 0x8B && p[1] == 0x44 && p[2] == 0x24) ||
           (p[0] == 0x53 || p[0] == 0x56 || p[0] == 0x57);
}

inline std::uintptr_t find_ascii_string_va(const std::uint8_t* image_bytes,
                                           std::uintptr_t image_base,
                                           std::size_t image_size,
                                           const char* needle) {
    const std::size_t len = std::strlen(needle);
    if (len == 0 || image_size <= len) return 0;
    for (std::size_t i = 0; i + len < image_size; ++i) {
        if (std::memcmp(image_bytes + i, needle, len) == 0 && image_bytes[i + len] == 0x00) {
            return image_base + i;
        }
    }
    return 0;
}

inline std::uintptr_t extract_g_game_in_window(const std::uint8_t* image_bytes,
                                               std::uintptr_t image_base,
                                               std::size_t image_size,
                                               std::size_t start_off,
                                               std::size_t end_off,
                                               std::size_t prefer_near = static_cast<std::size_t>(-1)) {
    if (start_off >= end_off || end_off + 6 > image_size) return 0;
    const std::size_t min_data_off = (image_size / 2u < 0x00280000u) ? (image_size / 2u) : 0x00280000u;
    const std::uintptr_t min_data_va = image_base + min_data_off;
    const std::uintptr_t max_data_va = image_base + image_size;
    std::uintptr_t best = 0;
    std::size_t best_dist = static_cast<std::size_t>(-1);
    for (std::size_t i = start_off; i < end_off; ++i) {
        std::uintptr_t candidate = 0;
        if (image_bytes[i] == 0xA1) { // mov eax, [imm32]
            candidate = static_cast<std::uintptr_t>(read_u32_le(image_bytes + i + 1));
        } else if (image_bytes[i] == 0x8B &&
                   (image_bytes[i + 1] == 0x0D || image_bytes[i + 1] == 0x15 ||
                    image_bytes[i + 1] == 0x1D || image_bytes[i + 1] == 0x35 ||
                    image_bytes[i + 1] == 0x3D)) {
            // mov ecx/edx/ebx/esi/edi, [imm32]
            candidate = static_cast<std::uintptr_t>(read_u32_le(image_bytes + i + 2));
        }
        if (candidate >= min_data_va && candidate < max_data_va && (candidate & 3u) == 0u) {
            if (prefer_near == static_cast<std::size_t>(-1)) {
                return candidate;
            }
            const std::size_t dist = (i >= prefer_near) ? (i - prefer_near) : (prefer_near - i);
            if (dist < best_dist) {
                best_dist = dist;
                best = candidate;
            }
        }
    }
    return best;
}

// Locate GameApp::m_prefs.bRequirePreload offset near "Mesh preload error" reference
// Works identically across Steam, GOG, and Retail Windows builds.
inline std::uintptr_t detect_preload_flag_offset(const std::uint8_t* image_bytes,
                                                 std::uintptr_t image_base,
                                                 std::size_t image_size) {
    const std::uintptr_t msg_va = find_ascii_string_va(
        image_bytes, image_base, image_size, "Mesh preload error: '%s' <%s>");
    if (msg_va == 0) return 0;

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
                    disp = read_u32_le(image_bytes + j + 2);
                } else if (image_bytes[j] == 0xF6 && image_bytes[j + 1] >= 0x80 && image_bytes[j + 1] <= 0x87 &&
                           (image_bytes[j + 1] & 7u) != 4u && image_bytes[j + 6] == 0x01) {
                    disp = read_u32_le(image_bytes + j + 2);
                } else if (image_bytes[j] == 0x0F && image_bytes[j + 1] == 0xB6 &&
                           image_bytes[j + 2] >= 0x80 && image_bytes[j + 2] <= 0xBF &&
                           (image_bytes[j + 2] & 7u) != 4u) {
                    disp = read_u32_le(image_bytes + j + 3);
                } else if (image_bytes[j] == 0xE8 && j + 12 <= i) {
                    // Case 2: Non-inlined call GameApp::GetPrefs() followed by [eax+0x10] test/cmp
                    const std::int32_t rel = static_cast<std::int32_t>(read_u32_le(image_bytes + j + 1));
                    const std::int64_t target = static_cast<std::int64_t>(j) + 5 + static_cast<std::int64_t>(rel);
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
                    if (tests_off_10 && target > 0 &&
                        static_cast<std::uint64_t>(target) + 24u < static_cast<std::uint64_t>(image_size)) {
                        for (std::size_t t = static_cast<std::size_t>(target);
                             t + 6 <= static_cast<std::size_t>(target) + 24; ++t) {
                            std::uint32_t base_disp = 0;
                            if (image_bytes[t] == 0x8D && image_bytes[t + 1] >= 0x80 && image_bytes[t + 1] <= 0x87 &&
                                (image_bytes[t + 1] & 7u) != 4u) {
                                base_disp = read_u32_le(image_bytes + t + 2);
                            } else if (image_bytes[t] == 0x05) {
                                base_disp = read_u32_le(image_bytes + t + 1);
                            } else if (image_bytes[t] == 0x81 && image_bytes[t + 1] >= 0xC0 && image_bytes[t + 1] <= 0xC7) {
                                base_disp = read_u32_le(image_bytes + t + 2);
                            }
                            if (base_disp >= 0x6000u && base_disp <= 0xD000u) {
                                disp = base_disp + 0x10u;
                                break;
                            }
                        }
                    }
                }
                if (disp >= 0x6000u && disp <= 0xD000u) {
                    return static_cast<std::uintptr_t>(disp);
                }
            }
        }
    }
    return 0;
}

// Locate g_game pointer across any Windows build via string cross-references
// ("Mesh preload error", "GameApp::StartUp InitLua2()", "SetupLevelMenu").
inline std::uintptr_t detect_g_game_via_string_xrefs(const std::uint8_t* image_bytes,
                                                     std::uintptr_t image_base,
                                                     std::size_t image_size) {
    static constexpr const char* kAnchors[] = {
        "Mesh preload error: '%s' <%s>",
        "GameApp::StartUp InitLua2() completed in %.2f seconds",
        "SetupLevelMenu",
    };
    for (const char* anchor : kAnchors) {
        const std::uintptr_t str_va = find_ascii_string_va(image_bytes, image_base, image_size, anchor);
        if (str_va == 0) continue;
        const std::uint8_t push_pat[5] = {
            0x68,
            static_cast<std::uint8_t>(str_va & 0xFFu),
            static_cast<std::uint8_t>((str_va >> 8) & 0xFFu),
            static_cast<std::uint8_t>((str_va >> 16) & 0xFFu),
            static_cast<std::uint8_t>((str_va >> 24) & 0xFFu),
        };
        for (std::size_t i = 128; i + 128 < image_size; ++i) {
            if (std::memcmp(image_bytes + i, push_pat, 5) == 0) {
                const std::uintptr_t g = extract_g_game_in_window(
                    image_bytes, image_base, image_size, i - 128, i + 96, i);
                if (g != 0) return g;
            }
        }
    }
    return 0;
}

} // namespace detail

// Strategy A: Verified Steam Windows Psychonauts.exe (sha1 21e9b89c80347c8360a8ce4b17ce45e7cd1d4a07)
// factual RVAs documented by DrDecki/psychonauts-decomp (engine/functions.csv & engine.h).
// Dynamically rebased by `image_base` so ASLR / Wine relocation works cleanly.
inline Win32LuaOffsets detect_steam_win32_offsets_in_image(const std::uint8_t* image_bytes,
                                                           std::uintptr_t image_base,
                                                           std::size_t image_size) {
    Win32LuaOffsets out{};
    if (!image_bytes || image_base == 0 || image_size < 0x00300000u) {
        return out;
    }

    constexpr std::uintptr_t kSteamDefaultBase = 0x00400000u;
    const auto rebase = [&](std::uintptr_t steam_va) -> std::uintptr_t {
        return image_base + (steam_va - kSteamDefaultBase);
    };

    const std::uintptr_t kLoadNewLevelImpl = rebase(0x005bbaf0u);
    const std::uintptr_t kLuaGetTop        = rebase(0x006aef20u);
    const std::uintptr_t kLuaSetTop        = rebase(0x006aef40u);
    const std::uintptr_t kLuaType          = rebase(0x006af080u);
    const std::uintptr_t kLuaToNumber      = rebase(0x006af380u);
    const std::uintptr_t kLuaToString      = rebase(0x006af410u);
    const std::uintptr_t kLuaGetGlobal     = rebase(0x006af8c0u);
    const std::uintptr_t kLuaDoString      = rebase(0x006b0ca0u);
    // GameApp::m_scripts (0x9a34) + EScriptManager::m_L (0x08)
    constexpr std::uintptr_t kGameAppLuaStateOffset = 0x9a3cu;

    if (!detail::looks_like_msvc_fn(image_bytes, image_base, image_size, kLoadNewLevelImpl) ||
        !detail::looks_like_msvc_fn(image_bytes, image_base, image_size, kLuaGetTop) ||
        !detail::looks_like_msvc_fn(image_bytes, image_base, image_size, kLuaSetTop) ||
        !detail::looks_like_msvc_fn(image_bytes, image_base, image_size, kLuaType) ||
        !detail::looks_like_msvc_fn(image_bytes, image_base, image_size, kLuaToNumber) ||
        !detail::looks_like_msvc_fn(image_bytes, image_base, image_size, kLuaToString) ||
        !detail::looks_like_msvc_fn(image_bytes, image_base, image_size, kLuaGetGlobal) ||
        !detail::looks_like_msvc_fn(image_bytes, image_base, image_size, kLuaDoString)) {
        return out;
    }

    // Extract g_game global pointer from LoadNewLevel_impl (mov reg, [g_game])
    const std::size_t fn_off = kLoadNewLevelImpl - image_base;
    const std::size_t scan_end = (fn_off + 256 < image_size - 6) ? (fn_off + 256) : (image_size - 6);
    std::uintptr_t found_g_game =
        detail::extract_g_game_in_window(image_bytes, image_base, image_size, fn_off, scan_end);
    if (found_g_game == 0) {
        found_g_game = detail::detect_g_game_via_string_xrefs(image_bytes, image_base, image_size);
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
    out.game_app_preload_flag_offset = detail::detect_preload_flag_offset(image_bytes, image_base, image_size);
    out.detected_build = "steam-v2011";
    return out;
}

// Strategy B: GOG / Retail / Humble / Shifted Windows Psychonauts.exe Auto-Detector.
// Locates the contiguous Lua 4.0 lapi.obj + ldo.obj block via `lua_gettop(L)`'s signature
// (`(L->top - L->Cbase) >> 3` -> `sar reg, 3`) and verifies all 6 sibling Lua 4.0 C API
// function prologues (`lua_settop`..`lua_dostring`), then resolves `g_game` and
// `bRequirePreload` via PE string cross-references.
inline Win32LuaOffsets detect_shifted_win32_offsets_in_image(const std::uint8_t* image_bytes,
                                                             std::uintptr_t image_base,
                                                             std::size_t image_size) {
    Win32LuaOffsets out{};
    if (!image_bytes || image_base == 0 || image_size < 0x00200000u) {
        return out;
    }

    // Relative Lua 4.0 lapi.obj + ldo.obj spacing from lua_gettop in Double Fine's MSVC build
    constexpr std::uintptr_t kOffSetTop    = 0x0020u;
    constexpr std::uintptr_t kOffType      = 0x0160u;
    constexpr std::uintptr_t kOffToNumber  = 0x0460u;
    constexpr std::uintptr_t kOffToString  = 0x04F0u;
    constexpr std::uintptr_t kOffGetGlobal = 0x09A0u;
    constexpr std::uintptr_t kOffDoString  = 0x1D80u;

    const std::size_t scan_limit = (image_size > (kOffDoString + 64u)) ? (image_size - (kOffDoString + 64u)) : 0;
    for (std::size_t off = 0x1000u; off < scan_limit; off += 0x10u) {
        const std::uintptr_t cand = image_base + off;
        if (!detail::looks_like_msvc_fn(image_bytes, image_base, image_size, cand)) continue;

        // Verify lua_gettop body: computes `(L->top - L->Cbase) >> 3` (sar reg, 3: C1 F8..FA 03)
        // and returns (`C3`) within 32 bytes.
        bool has_sar3 = false;
        bool has_ret = false;
        for (std::size_t k = 0; k < 32 && off + k < image_size; ++k) {
            if (k + 3 <= 32 && off + k + 3 <= image_size &&
                image_bytes[off + k] == 0xC1 &&
                (image_bytes[off + k + 1] == 0xF8 || image_bytes[off + k + 1] == 0xF9 ||
                 image_bytes[off + k + 1] == 0xFA) &&
                image_bytes[off + k + 2] == 0x03) {
                has_sar3 = true;
            }
            if (image_bytes[off + k] == 0xC3) {
                has_ret = true;
                break;
            }
        }
        if (!has_sar3 || !has_ret) continue;

        // Verify all 6 sibling Lua 4.0 C API entrypoints land on MSVC function prologues
        if (!detail::looks_like_msvc_fn(image_bytes, image_base, image_size, cand + kOffSetTop) ||
            !detail::looks_like_msvc_fn(image_bytes, image_base, image_size, cand + kOffType) ||
            !detail::looks_like_msvc_fn(image_bytes, image_base, image_size, cand + kOffToNumber) ||
            !detail::looks_like_msvc_fn(image_bytes, image_base, image_size, cand + kOffToString) ||
            !detail::looks_like_msvc_fn(image_bytes, image_base, image_size, cand + kOffGetGlobal) ||
            !detail::looks_like_msvc_fn(image_bytes, image_base, image_size, cand + kOffDoString)) {
            continue;
        }

        // Verify lua_dostring calls lua_dobuffer (`E8 rel32`) within its first 64 bytes
        bool dostring_has_call = false;
        const std::size_t ds_off = off + kOffDoString;
        for (std::size_t k = 0; k + 5 <= 64 && ds_off + k + 5 < image_size; ++k) {
            if (image_bytes[ds_off + k] == 0xE8) {
                dostring_has_call = true;
                break;
            }
        }
        if (!dostring_has_call) continue;

        const std::uintptr_t g_game = detail::detect_g_game_via_string_xrefs(image_bytes, image_base, image_size);
        if (g_game == 0) {
            return out;
        }

        out.script_vm_singleton = g_game;
        out.lua_state_member_offset = 0x9a3cu;
        out.lua_gettop = cand;
        out.lua_settop = cand + kOffSetTop;
        out.lua_type = cand + kOffType;
        out.lua_tonumber = cand + kOffToNumber;
        out.lua_tostring = cand + kOffToString;
        out.lua_getglobal = cand + kOffGetGlobal;
        out.lua_dostring = cand + kOffDoString;
        out.game_app_preload_flag_offset = detail::detect_preload_flag_offset(image_bytes, image_base, image_size);
        out.detected_build = "gog-or-shifted-pe";
        return out;
    }

    return out;
}

// Unified Windows Psychonauts.exe PE auto-detector (tries Steam first, then GOG/shifted PE scanner).
inline Win32LuaOffsets detect_win32_offsets_in_image(const std::uint8_t* image_bytes,
                                                     std::uintptr_t image_base,
                                                     std::size_t image_size) {
    Win32LuaOffsets steam = detect_steam_win32_offsets_in_image(image_bytes, image_base, image_size);
    if (steam.is_complete()) {
        return steam;
    }
    return detect_shifted_win32_offsets_in_image(image_bytes, image_base, image_size);
}

// The jump that skips the "While you were away, your game was automatically paused" box when the
// game window has focus. `image` is the loaded game, at address `image_va`. Returns the offset in it
// of the 0x75 byte, only if the code is there once and opens that message.
inline std::optional<std::size_t> find_away_box_jump(const std::uint8_t* image, std::size_t size,
                                                     std::uintptr_t image_va) {
    // movzx edx,[ebp-5]; test edx,edx; jne; push 0; push 0; push 2; push <message key>
    static constexpr std::uint8_t kSite[] = {0x0F, 0xB6, 0x55, 0xFB, 0x85, 0xD2, 0x75, 0x2E,
                                             0x6A, 0x00, 0x6A, 0x00, 0x6A, 0x02, 0x68};
    static constexpr char kKey[] = "/GLPC025TO/";
    std::optional<std::size_t> found;
    for (std::size_t i = 0; i + sizeof(kSite) + 4 <= size; ++i) {
        if (std::memcmp(image + i, kSite, sizeof(kSite)) != 0) continue;
        std::uint32_t va = 0;
        const std::size_t key_at = i + sizeof(kSite); // where the pushed address is
        std::memcpy(&va, &image[key_at], sizeof(va));
        if (va < image_va || size < sizeof(kKey) || va - image_va > size - sizeof(kKey)) continue;
        if (std::memcmp(image + (va - image_va), kKey, sizeof(kKey)) != 0) continue;
        if (found) return std::nullopt;
        found = i + 6;
    }
    return found;
}

} // namespace psycoop
