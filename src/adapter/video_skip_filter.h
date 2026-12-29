#pragma once

#include <cctype>
#include <cstddef>
#include <cstring>
#include <string>

namespace psycoop {

// Fast O(1) tail check: true iff `path` ends with ".bik" (case-insensitive).
inline bool is_bik_path(const char* path) {
    if (!path) return false;
    const std::size_t len = std::strlen(path);
    if (len < 4) return false;
    const auto lc = [](char c) {
        return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    };
    return lc(path[len - 4]) == '.' &&
           lc(path[len - 3]) == 'b' &&
           lc(path[len - 2]) == 'i' &&
           lc(path[len - 1]) == 'k';
}

// True for opening publisher / studio / middleware logo Bink videos across
// Linux, macOS, and Windows (GOG, Steam, and retail) builds of Psychonauts.
inline bool is_opening_logo_bik(const char* path) {
    if (!is_bik_path(path)) return false;
    const char* base = path;
    for (const char* p = path; *p; ++p) {
        if (*p == '/' || *p == '\\') {
            base = p + 1;
        }
    }
    std::string lower;
    lower.reserve(32);
    for (const char* p = base; *p; ++p) {
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*p))));
    }
    return lower == "dflogo.bik" ||
           lower == "majesco.bik" ||
           lower == "majescologo.bik" ||
           lower == "thq.bik" ||
           lower == "budcat.bik" ||
           lower == "bink.bik" ||
           lower == "nvidia.bik" ||
           lower == "atari.bik" ||
           lower == "legal.bik" ||
           lower == "esrb.bik" ||
           lower.find("logo") != std::string::npos;
}

inline bool is_story_intro_bik(const char* path) {
    if (!is_bik_path(path)) return false;
    const char* base = path;
    for (const char* p = path; *p; ++p) {
        if (*p == '/' || *p == '\\') {
            base = p + 1;
        }
    }
    std::string lower;
    lower.reserve(16);
    for (const char* p = base; *p; ++p) {
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*p))));
    }
    return lower == "intro.bik";
}

// Decides whether a native C++ Bink video open should be blocked:
// - Never blocks anything outside active multiplayer (standby mode).
// - When `skip_intro` is enabled ("Start Directly in World"), ALWAYS blocks
//   opening logo videos (DFLogo.bik, Majesco.bik, etc.) in BOTH Open-World
//   and Story Co-op modes.
// - When `show_story_intro` is true, allows intro.bik through so players can
//   watch Psychonauts' opening story cutscene before starting Co-op.
// - When `keep_cutscenes` is false (Open-World Free-Roam mode), also blocks
//   pre-rendered story Bink cutscenes.
// - When `keep_cutscenes` is true (Story Co-op mode), preserves all story
//   Bink videos (only blocking opening logos when `skip_intro` is enabled).
inline bool should_skip_bink_video(const char* path,
                                   bool active_multiplayer,
                                   bool skip_intro,
                                   bool keep_cutscenes,
                                   bool show_story_intro = false) {
    if (!active_multiplayer || !is_bik_path(path)) {
        return false;
    }
    if (show_story_intro && is_story_intro_bik(path)) {
        return false;
    }
    if (skip_intro && is_opening_logo_bik(path)) {
        return true;
    }
    if (!keep_cutscenes) {
        return true;
    }
    return false;
}

} // namespace psycoop
