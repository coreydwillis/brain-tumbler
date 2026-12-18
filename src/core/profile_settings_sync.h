#pragma once

// Cross-platform reader & Lua bridge for Psychonauts user Profile *.ini settings
// and inherited Psychonauts Launcher modernization overrides.
// Ensures mouse camera inversion (InvertCamVert / InvertCamHoriz / InvertFPCam),
// MouseSensitivity, JoystickDeadzone, SmartCamera, and EnableRumble are respected
// in multiplayer even when auto-warping directly past the STMU profile select menu.

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace psycoop {

struct LoadedProfileSettings {
    bool found_profile = false;
    bool has_launcher_override = false;
    std::string source_path;
    bool invert_cam_horiz = false;
    bool invert_cam_vert = false;
    bool invert_fp_cam = false;
    bool smart_camera = true;
    bool enable_rumble = true;
    float mouse_sensitivity = 0.5f;
    float joystick_deadzone = 0.15f;

    bool should_apply() const { return found_profile || has_launcher_override; }
};

inline bool parse_profile_bool_str(const std::string& raw, bool fallback) {
    std::string low;
    low.reserve(raw.size());
    for (unsigned char c : raw) {
        if (!std::isspace(c)) low.push_back(static_cast<char>(std::tolower(c)));
    }
    if (low == "true" || low == "1" || low == "yes") return true;
    if (low == "false" || low == "0" || low == "no") return false;
    return fallback;
}

inline bool parse_profile_ini_file(const std::filesystem::path& ini_path, LoadedProfileSettings& out) {
    std::ifstream ifs(ini_path);
    if (!ifs) {
        return false;
    }
    std::string section;
    std::string line;
    bool saw_global_key = false;
    while (std::getline(ifs, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto start = line.find_first_not_of(" \t");
        if (start == std::string::npos) continue;
        const std::string trimmed = line.substr(start);
        if (trimmed[0] == '#' || trimmed[0] == ';') continue;
        if (trimmed.front() == '[' && trimmed.back() == ']') {
            section.clear();
            for (std::size_t i = 1; i + 1 < trimmed.size(); ++i) {
                section.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(trimmed[i]))));
            }
            continue;
        }
        if (section != "global") continue;
        const auto eq = trimmed.find('=');
        if (eq == std::string::npos) continue;

        std::string key;
        for (std::size_t i = 0; i < eq; ++i) {
            unsigned char c = static_cast<unsigned char>(trimmed[i]);
            if (!std::isspace(c)) key.push_back(static_cast<char>(std::tolower(c)));
        }
        std::string val = trimmed.substr(eq + 1);
        const auto vstart = val.find_first_not_of(" \t");
        val = (vstart == std::string::npos) ? "" : val.substr(vstart);

        if (key == "invertcamhoriz") {
            out.invert_cam_horiz = parse_profile_bool_str(val, out.invert_cam_horiz);
            saw_global_key = true;
        } else if (key == "invertcamvert") {
            out.invert_cam_vert = parse_profile_bool_str(val, out.invert_cam_vert);
            saw_global_key = true;
        } else if (key == "invertfpcam") {
            out.invert_fp_cam = parse_profile_bool_str(val, out.invert_fp_cam);
            saw_global_key = true;
        } else if (key == "smartcamera") {
            out.smart_camera = parse_profile_bool_str(val, out.smart_camera);
            saw_global_key = true;
        } else if (key == "enablerumble") {
            out.enable_rumble = parse_profile_bool_str(val, out.enable_rumble);
            saw_global_key = true;
        } else if (key == "mousesensitivity") {
            char* endp = nullptr;
            const float v = std::strtof(val.c_str(), &endp);
            if (endp != val.c_str() && v >= 0.05f && v <= 5.0f) {
                out.mouse_sensitivity = v;
                saw_global_key = true;
            }
        } else if (key == "joystickdeadzone") {
            char* endp = nullptr;
            const float v = std::strtof(val.c_str(), &endp);
            if (endp != val.c_str() && v >= 0.0f && v <= 0.95f) {
                out.joystick_deadzone = v;
                saw_global_key = true;
            }
        }
    }
    if (saw_global_key) {
        out.found_profile = true;
        out.source_path = ini_path.string();
    }
    return saw_global_key;
}

inline LoadedProfileSettings load_user_profile_settings(const std::filesystem::path& game_dir = {},
                                                        const std::filesystem::path& explicit_profiles_root = {}) {
    LoadedProfileSettings out{};
    std::vector<std::filesystem::path> roots;
    if (!explicit_profiles_root.empty()) {
        roots.push_back(explicit_profiles_root);
    } else {
#ifdef _WIN32
        if (const char* appdata = std::getenv("APPDATA"); appdata && appdata[0] != '\0') {
            roots.push_back(std::filesystem::path(appdata) / "Psychonauts" / "Profiles");
        }
#elif defined(__APPLE__)
        if (const char* home = std::getenv("HOME"); home && home[0] != '\0') {
            roots.push_back(std::filesystem::path(home) / "Library/Application Support/Psychonauts/Profiles");
        }
#else
        if (const char* home = std::getenv("HOME"); home && home[0] != '\0') {
            roots.push_back(std::filesystem::path(home) / ".local/share/Psychonauts/Profiles");
        }
#endif
        if (!game_dir.empty()) {
            roots.push_back(game_dir / "Profiles");
            roots.push_back(game_dir.parent_path() / "Profiles");
        }
    }

    std::filesystem::path newest_ini;
    std::filesystem::file_time_type newest_time{};
    bool has_newest = false;
    std::error_code ec;
    for (const auto& root : roots) {
        if (root.empty() || !std::filesystem::is_directory(root, ec)) continue;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(root, ec)) {
            if (ec) break;
            if (!entry.is_regular_file(ec)) continue;
            std::string ext = entry.path().extension().string();
            for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (ext != ".ini") continue;
            const auto mt = entry.last_write_time(ec);
            if (ec) continue;
            if (!has_newest || mt > newest_time) {
                newest_time = mt;
                newest_ini = entry.path();
                has_newest = true;
            }
        }
    }

    if (has_newest) {
        parse_profile_ini_file(newest_ini, out);
    }

    // Apply explicit Psychonauts Launcher modernization overrides from environment
    if (const char* uninv = std::getenv("PSYCOOP_UNINVERT_CAMERA"); uninv && uninv[0] != '\0') {
        if (parse_profile_bool_str(uninv, false)) {
            out.invert_cam_vert = true;
            out.invert_cam_horiz = true;
            out.invert_fp_cam = false;
            out.has_launcher_override = true;
        }
    }
    if (const char* dsc = std::getenv("PSYCOOP_DISABLE_SMART_CAMERA"); dsc && dsc[0] != '\0') {
        if (parse_profile_bool_str(dsc, false)) {
            out.smart_camera = false;
            out.has_launcher_override = true;
        }
    }
    return out;
}

inline std::string format_apply_profile_settings_lua(const LoadedProfileSettings& s) {
    char buf[384];
    std::snprintf(
        buf, sizeof(buf),
        "if SetCamInvertYaw then SetCamInvertYaw(%d) end; "
        "if SetCamInvertPitch then SetCamInvertPitch(%d) end; "
        "if SetCamFirstPersonInvertPitch then SetCamFirstPersonInvertPitch(%d) end; "
        "if SetDeadZone then SetDeadZone(%.3f) end; "
        "if EnableRumble then EnableRumble(%d) end",
        s.invert_cam_horiz ? 1 : 0,
        s.invert_cam_vert ? 1 : 0,
        s.invert_fp_cam ? 1 : 0,
        std::clamp(s.joystick_deadzone, 0.0f, 0.95f),
        s.enable_rumble ? 1 : 0);
    return std::string(buf);
}

} // namespace psycoop
