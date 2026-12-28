#include "net/player_id.h"

#include <hydrogen.h>

#include <cstdint>
#include <cstring>
#include <vector>

namespace psycoop {
namespace {

constexpr char kRoomContext[] = "BTRoomID";
constexpr char kPlayerContext[] = "BTPlayer";

bool ready() {
    static const bool initialized = hydro_init() == 0;
    return initialized;
}

std::string to_hex(const std::uint8_t* data, std::size_t size) {
    std::vector<char> out(size * 2 + 1);
    hydro_bin2hex(out.data(), out.size(), data, size);
    return {out.data(), size * 2};
}

// Only our own spelling, so one key can't be written in two ways
bool from_hex(const std::string& text, std::uint8_t* data, std::size_t size) {
    return text.size() == size * 2 && text.find_first_not_of("0123456789abcdef") == std::string::npos &&
           hydro_hex2bin(data, size, text.data(), text.size(), nullptr, nullptr) == static_cast<int>(size);
}

std::string sign(const std::string& text, const char* context, const std::uint8_t* secret) {
    std::uint8_t signature[hydro_sign_BYTES];
    if (hydro_sign_create(signature, text.data(), text.size(), context, secret) != 0) return {};
    return to_hex(signature, sizeof signature);
}

bool verify(const std::string& text, const char* context, const std::string& key, const std::string& signature) {
    std::uint8_t pk[hydro_sign_PUBLICKEYBYTES], raw[hydro_sign_BYTES];
    return ready() && from_hex(key, pk, sizeof pk) && from_hex(signature, raw, sizeof raw) &&
           hydro_sign_verify(raw, text.data(), text.size(), context, pk) == 0;
}

RoomKey room_key(const hydro_sign_keypair& pair) {
    return {to_hex(pair.pk, sizeof pair.pk), to_hex(pair.sk, sizeof pair.sk)};
}

} // namespace

RoomKey new_room_key() {
    if (!ready()) return {};
    hydro_sign_keypair pair{};
    hydro_sign_keygen(&pair);
    RoomKey out = room_key(pair);
    hydro_memzero(&pair, sizeof pair);
    return out;
}

RoomKey read_room_key(const std::string& secret) {
    hydro_sign_keypair pair{};
    if (!from_hex(secret, pair.sk, sizeof pair.sk)) return {};
    // A secret key ends with its open one
    std::memcpy(pair.pk, pair.sk + sizeof pair.sk - sizeof pair.pk, sizeof pair.pk);
    const RoomKey out = room_key(pair);
    hydro_memzero(&pair, sizeof pair);
    return check_room(out.open, sign_room(out, "test"), "test") ? out : RoomKey{};
}

std::string sign_room(const RoomKey& key, const std::string& host) {
    std::uint8_t sk[hydro_sign_SECRETKEYBYTES];
    if (!ready() || !from_hex(key.secret, sk, sizeof sk)) return {};
    std::string out = sign(host, kRoomContext, sk);
    hydro_memzero(sk, sizeof sk);
    return out;
}

bool check_room(const std::string& room, const std::string& signature, const std::string& host) {
    return !host.empty() && verify(host, kRoomContext, room, signature);
}

std::string new_player_secret() {
    if (!ready()) return {};
    std::uint8_t raw[hydro_hash_KEYBYTES];
    hydro_random_buf(raw, sizeof raw);
    std::string out = to_hex(raw, sizeof raw);
    hydro_memzero(raw, sizeof raw);
    return out;
}

bool valid_player_secret(const std::string& secret) {
    std::uint8_t raw[hydro_hash_KEYBYTES];
    const bool ok = from_hex(secret, raw, sizeof raw);
    hydro_memzero(raw, sizeof raw);
    return ok;
}

PlayerProof prove_player(const std::string& secret, const std::string& room, const std::string& host, const std::string& challenge) {
    std::uint8_t raw[hydro_hash_KEYBYTES], seed[hydro_sign_SEEDBYTES];
    if (!ready() || room.empty() || !from_hex(secret, raw, sizeof raw)) return {};
    hydro_hash_hash(seed, sizeof seed, room.data(), room.size(), kPlayerContext, raw);
    hydro_sign_keypair pair{};
    hydro_sign_keygen_deterministic(&pair, seed);
    const PlayerProof out{to_hex(pair.pk, sizeof pair.pk), sign(room + "|" + host + "|" + challenge, kPlayerContext, pair.sk)};
    hydro_memzero(raw, sizeof raw);
    hydro_memzero(seed, sizeof seed);
    hydro_memzero(&pair, sizeof pair);
    return out;
}

std::string check_player(const PlayerProof& proof, const std::string& room, const std::string& host, const std::string& challenge) {
    if (!verify(room + "|" + host + "|" + challenge, kPlayerContext, proof.key, proof.signature)) return {};
    return proof.key.substr(0, kPlayerIdSize);
}

} // namespace psycoop
