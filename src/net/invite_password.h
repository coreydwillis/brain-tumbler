#pragma once

// A room password inside an invite, for hosts who choose to include it: the invite's last part becomes
// #FINGERPRINT.PASSWORD, with the password in URL-safe base64 so any character fits. This only keeps
// links in one piece. It doesn't hide the password from someone who has the invite.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace psycoop {

inline constexpr std::size_t kMaxInvitePassword = 64;

inline std::string encode_invite_password(const std::string& password) {
    static constexpr char kChars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;
    std::uint32_t bits = 0;
    int have = 0;
    for (unsigned char c : password) {
        bits = (bits << 8 | c) & 0xFFFFFF;
        have += 8;
        while (have >= 6) {
            have -= 6;
            out.push_back(kChars[(bits >> have) & 63]);
        }
    }
    if (have > 0) out.push_back(kChars[(bits << (6 - have)) & 63]);
    return out;
}

// Empty when the text isn't a password this game could have made
inline std::optional<std::string> decode_invite_password(const std::string& text) {
    std::string out;
    std::uint32_t bits = 0;
    int have = 0;
    for (char c : text) {
        int v = 0;
        if (c >= 'A' && c <= 'Z') v = c - 'A';
        else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
        else if (c >= '0' && c <= '9') v = c - '0' + 52;
        else if (c == '-') v = 62;
        else if (c == '_') v = 63;
        else return std::nullopt;
        bits = (bits << 6 | static_cast<std::uint32_t>(v)) & 0xFFFFFF;
        have += 6;
        if (have >= 8) {
            have -= 8;
            const auto byte = static_cast<unsigned char>((bits >> have) & 0xFF);
            if (byte < 0x20 || byte == 0x7F) return std::nullopt;
            out.push_back(static_cast<char>(byte));
        }
    }
    if (out.empty() || out.size() > kMaxInvitePassword || encode_invite_password(out) != text) return std::nullopt;
    return out;
}

} // namespace psycoop
