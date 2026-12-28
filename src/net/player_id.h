#pragma once
// Lets a host recognize a player who comes back under another name, without letting two hosts compare notes.
//
// Each installation makes a random secret once. For each room it makes a separate signing key from that secret and
// the room's own key, so a player's ID in one room says nothing about their ID in another. The room signs its key
// together with the key of the host in charge, so a host can't ask for the IDs of someone else's room.

#include <string>

namespace psycoop {

// Kept by the host, and handed to the next one with the bans
struct RoomKey {
    std::string open, secret;   // hex. The secret part has the open one in it.
    bool valid() const { return !open.empty() && !secret.empty(); }
};
RoomKey new_room_key();
RoomKey read_room_key(const std::string& secret);   // empty when the text isn't one

// `host` is the fingerprint of the host's key for this session (PsyNet::fingerprint)
std::string sign_room(const RoomKey& key, const std::string& host);
bool check_room(const std::string& room, const std::string& signature, const std::string& host);

std::string new_player_secret();
bool valid_player_secret(const std::string& secret);

// What a player sends: their key for this room, and proof that it's theirs, for one challenge
struct PlayerProof {
    std::string key, signature;
};
PlayerProof prove_player(const std::string& secret, const std::string& room, const std::string& host, const std::string& challenge);
// Their ID in this room, or empty when the proof isn't right
std::string check_player(const PlayerProof& proof, const std::string& room, const std::string& host, const std::string& challenge);
inline constexpr unsigned kPlayerIdSize = 32;

} // namespace psycoop
