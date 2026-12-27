#pragma once

// Clean-room cryptographic/security utilities for multiplayer:
// - SHA-256 (FIPS 180-4) for salted lobby password verification (zero plaintext over the wire)
// - Constant-time byte/string comparison (prevents password timing side-channels)
// - Input sanitizers for names, room codes, and server labels

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace psycoop {

namespace detail {

inline std::uint32_t rotr32(std::uint32_t x, std::uint32_t n) {
    return (x >> n) | (x << (32u - n));
}

} // namespace detail

inline std::array<std::uint8_t, 32> sha256_bytes(const std::uint8_t* data, std::size_t len) {
    static constexpr std::uint32_t kK[64] = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
        0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
        0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
        0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
        0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
        0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
        0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
        0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
    };

    std::uint32_t h[8] = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u,
    };

    auto process_block = [&](const std::uint8_t blk[64]) {
        std::uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            w[i] = (static_cast<std::uint32_t>(blk[i * 4]) << 24) |
                   (static_cast<std::uint32_t>(blk[i * 4 + 1]) << 16) |
                   (static_cast<std::uint32_t>(blk[i * 4 + 2]) << 8) |
                   static_cast<std::uint32_t>(blk[i * 4 + 3]);
        }
        for (int i = 16; i < 64; ++i) {
            const std::uint32_t s0 = detail::rotr32(w[i - 15], 7) ^ detail::rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = detail::rotr32(w[i - 2], 17) ^ detail::rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
        std::uint32_t e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            const std::uint32_t S1 = detail::rotr32(e, 6) ^ detail::rotr32(e, 11) ^ detail::rotr32(e, 25);
            const std::uint32_t ch = (e & f) ^ ((~e) & g);
            const std::uint32_t t1 = hh + S1 + ch + kK[i] + w[i];
            const std::uint32_t S0 = detail::rotr32(a, 2) ^ detail::rotr32(a, 13) ^ detail::rotr32(a, 22);
            const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t t2 = S0 + maj;
            hh = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
        h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    };

    std::size_t off = 0;
    while (off + 64 <= len) {
        process_block(data + off);
        off += 64;
    }

    std::uint8_t tail[128] = {};
    const std::size_t rem = len - off;
    if (rem > 0) {
        std::memcpy(tail, data + off, rem);
    }
    tail[rem] = 0x80u;
    const std::size_t total_blocks = (rem + 9 <= 64) ? 1 : 2;
    const std::uint64_t bit_len = static_cast<std::uint64_t>(len) * 8ull;
    const std::size_t len_off = total_blocks * 64 - 8;
    for (int i = 0; i < 8; ++i) {
        tail[len_off + i] = static_cast<std::uint8_t>((bit_len >> ((7 - i) * 8)) & 0xFFu);
    }
    process_block(tail);
    if (total_blocks == 2) {
        process_block(tail + 64);
    }

    std::array<std::uint8_t, 32> out{};
    for (int i = 0; i < 8; ++i) {
        out[i * 4 + 0] = static_cast<std::uint8_t>((h[i] >> 24) & 0xFFu);
        out[i * 4 + 1] = static_cast<std::uint8_t>((h[i] >> 16) & 0xFFu);
        out[i * 4 + 2] = static_cast<std::uint8_t>((h[i] >> 8) & 0xFFu);
        out[i * 4 + 3] = static_cast<std::uint8_t>(h[i] & 0xFFu);
    }
    return out;
}

inline std::string sha256_hex(const std::string& input) {
    const auto digest = sha256_bytes(reinterpret_cast<const std::uint8_t*>(input.data()), input.size());
    char buf[65];
    for (std::size_t i = 0; i < 32; ++i) {
        std::snprintf(buf + i * 2, 3, "%02x", static_cast<unsigned>(digest[i]));
    }
    buf[64] = '\0';
    return std::string(buf, 64);
}

// Domain-separated lobby password token (never sends plaintext passwords over UDP).
// Empty password maps to empty token.
inline std::string hash_lobby_password(const std::string& password, const std::string& domain_salt = "brain-tumbler-v1") {
    if (password.empty()) return {};
    // Iterative stretching (1024 rounds) slows offline dictionary attempts on captured UDP handshakes
    std::string state = domain_salt + ":" + password;
    for (int i = 0; i < 1024; ++i) {
        state = sha256_hex(state + ":" + domain_salt);
    }
    return state;
}

// What a joiner sends instead of the secret itself. It's different for every challenge.
inline std::string challenge_proof(const std::string& kind, const std::string& challenge, const std::string& secret) {
    return secret.empty() ? std::string() : sha256_hex(kind + "|" + challenge + "|" + secret);
}

inline bool constant_time_equals(const std::string& a, const std::string& b) {
    const std::size_t max_len = (a.size() > b.size()) ? a.size() : b.size();
    volatile std::uint8_t diff = (a.size() != b.size()) ? 1u : 0u;
    for (std::size_t i = 0; i < max_len; ++i) {
        const std::uint8_t ca = (i < a.size()) ? static_cast<std::uint8_t>(a[i]) : 0u;
        const std::uint8_t cb = (i < b.size()) ? static_cast<std::uint8_t>(b[i]) : 0u;
        diff = static_cast<std::uint8_t>(diff | (ca ^ cb));
    }
    return diff == 0u;
}

} // namespace psycoop
