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
    PlayerSnapshot      = 0x10, // Unreliable 30 Hz transform/anim/PSI state
    PlayerLevelChange   = 0x11, // Reliable level transition (e.g., CASA -> MMI1)
    PlayerCharacter     = 0x12, // Reliable character/model selection
    SavedDelta          = 0x20, // Reliable shared progression flag update
    EntitySnapshot      = 0x21, // Area-host entity/enemy state update
    WorldEvent          = 0x22, // Replicated world event (Global:save, goals, doors/switches/kills)
    NpcStateBatch       = 0x23, // Area-host 10 Hz batch of live NPC & enemy positions/yaws/anims
    SyncTableDelta      = 0x30, // gGlobalSyncTable / gPlayerSyncTable delta
    ChatMessage         = 0x40, // Lobby chat / command
    WarpCommand         = 0x41, // Host-initiated arena warp (e.g., Hide & Seek start)
    PlayerPing          = 0x42, // Psychic waypoint ping beacon (3D world marker + radar blip)
    PortalAction        = 0x43, // Diablo-style droppable 3D world portal open / close request
    ModCustomPacket     = 0x50, // Lua Mod API custom RPC packet
};

// Raise this whenever a packet's layout or meaning changes. PsyNet lists it with each room, so
// launchers can show rooms they can't join. Each launcher has its own copy, checked by a test.
inline constexpr std::uint8_t kProtocolVersion = 1;

struct PacketHeader {
    std::uint16_t magic = 0x5043; // 'PC' (psycoopdx)
    std::uint8_t protocol_version = kProtocolVersion;
    PacketType type = PacketType::HandshakeHello;
    std::uint8_t sender_global_index = 0;
    std::uint16_t payload_size = 0;
};

} // namespace psycoop
