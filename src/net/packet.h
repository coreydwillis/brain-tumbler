#pragma once

#include <cstdint>

namespace psycoop {

enum class PacketType : std::uint8_t {
    HandshakeHello      = 0x01,
    HandshakeWelcome    = 0x02,
    KeepAlive           = 0x03, // Periodic heartbeat to detect dropped peers
    PeerDisconnect      = 0x04, // Clean or timeout peer disconnect notification
    HandshakeReject     = 0x05, // Host -> Client: join rejected (e.g. wrong password or lobby full)
    Bundle              = 0x06, // Several messages in one datagram, some acknowledged (peer_channel.h)
    HandshakeChallenge  = 0x07, // Host -> Client: a random value to send back in the next Hello
    Dropped             = 0x08, // Host -> Client: you lost your place because nothing came from you for a while
    RoomBans            = 0x09, // Host -> the player who'd host next: the room's key and who's banned, in parts
    PlayerSnapshot      = 0x10, // Unreliable 30 Hz transform/anim/PSI state
    PlayerLevelChange   = 0x11, // Reliable level transition (e.g., CASA -> MMI1)
    PlayerCharacter     = 0x12, // Reliable character/model selection
    SavedDelta          = 0x20, // Reliable shared progression flag update
    EntitySnapshot      = 0x21, // Area-host entity/enemy state update
    Purse               = 0x24, // Arrowheads, cards, cores and cobwebs: what a player found and spent, or what's left
    WorldEvent          = 0x22, // Replicated world event (Global:save, goals, doors/switches/kills)
    NpcStateBatch       = 0x23, // Area-host 10 Hz batch of live NPC & enemy positions/yaws/anims
    CollectedList       = 0x25, // Host -> Client, on joining: what the group has collected in one level
    SyncTableDelta      = 0x30, // gGlobalSyncTable / gPlayerSyncTable delta
    ChatMessage         = 0x40, // Lobby chat / command
    WarpCommand         = 0x41, // Host-initiated arena warp (e.g., Hide & Seek start)
    PlayerPing          = 0x42, // Psychic waypoint ping beacon (3D world marker + radar blip)
    HudStatus           = 0x44, // Host -> clients: routine status, shown only when requested
    PortalAction        = 0x43, // Diablo-style droppable 3D world portal open / close request
    ModCustomPacket     = 0x50, // Lua Mod API custom RPC packet
};

// Raise this whenever players on this version and the last one shouldn't play together: a packet's
// layout or meaning changed, or there's a new game mode or rule the last version doesn't know.
// Both sides check it when someone joins, and room lists show it. Each launcher has its own copy,
// checked by a test. 1 is every version up to 2.0, which didn't check.
inline constexpr std::uint16_t kProtocolVersion = 10;

// The byte in front of every packet. Leave it alone: a different one is ignored without a word, so
// an older game would wait and time out instead of being told to update.
inline constexpr std::uint8_t kPacketFormat = 1;

// What the joining player reads when the versions differ
inline const char* version_mismatch(std::uint32_t joiner, std::uint32_t host) {
    if (joiner == host) return "";
    return joiner < host ? "This game needs a newer version of Brain Tumbler. Update yours to join."
                         : "The host has an older version of Brain Tumbler and needs to update.";
}

struct PacketHeader {
    std::uint16_t magic = 0x5043; // 'PC' (multiplayer)
    std::uint8_t format = kPacketFormat;
    PacketType type = PacketType::HandshakeHello;
    std::uint8_t sender_global_index = 0;
    std::uint16_t payload_size = 0;
};

} // namespace psycoop
