#pragma once

#include <cstdint>
#include <cstdlib>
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
    }
    return out;
}

} // namespace psycoop
