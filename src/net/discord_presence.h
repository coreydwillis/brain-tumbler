#pragma once

// Discord Rich Presence and one-click invites (like sm64coopdx), over Discord's local IPC socket.
//
// No Discord SDK is shipped or loaded. The game talks to the Discord desktop app through its
// documented local pipe (discord-ipc-0..9) and sets an activity with a party and a join secret.
// Friends then get Discord's own "Join" and "Invite to Join" buttons. The join secret is the
// room's normal online invite (braintumbler://host:port/ROOM), with the password only when the host asks for it, and the
// launchers hand it to their usual invite parser when Discord delivers it.
//
// All socket work runs on one background thread, so a slow or missing Discord never stalls a frame.

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace psycoop {

class CoopNetworkManager;
class GameModeManager;

// The Discord application that shows as "Playing Brain Tumbler". Corey creates it on
// discord.com/developers; its Application ID is public, not a secret. Empty keeps Discord off
// unless brain-tumbler.ini sets discord_app_id. Keep in step with the three launchers
// (tests/test_launcher_security.py checks that they match).
inline constexpr const char* kDefaultDiscordAppId = "1584431679290875946";

// Discord's IPC opcodes
enum class DiscordOpcode : std::uint32_t {
    Handshake = 0,
    Frame = 1,
    Close = 2,
    Ping = 3,
    Pong = 4,
};

struct DiscordPresenceState {
    bool in_session = false;
    bool is_host = false;
    std::string details;           // e.g. "Hide & Seek"
    std::string state;             // e.g. "Whispering Rock Summer Camp"
    std::string party_id;          // random id for this session (empty: no party)
    int party_size = 0;
    int party_max = 0;
    bool party_public = false;     // public parties let friends press Join on the profile
    std::string join_secret;       // braintumbler://host:port/ROOM (empty: no Join button)
    std::int64_t start_unix = 0;   // session start, for Discord's elapsed timer

    bool operator==(const DiscordPresenceState& o) const {
        return in_session == o.in_session && is_host == o.is_host && details == o.details &&
               state == o.state && party_id == o.party_id && party_size == o.party_size &&
               party_max == o.party_max && party_public == o.party_public &&
               join_secret == o.join_secret && start_unix == o.start_unix;
    }
    bool operator!=(const DiscordPresenceState& o) const { return !(*this == o); }
};

// ---- Pure helpers (unit tested) --------------------------------------------------------------

// Escapes a string for a JSON string literal, dropping control characters and cutting it to
// max_bytes on a UTF-8 boundary.
std::string discord_json_escape(const std::string& in, std::size_t max_bytes = 128);

// A Discord application ID is a snowflake: 17 to 20 decimal digits.
bool is_valid_discord_app_id(const std::string& id);

// The invite Discord hands to a friend who presses Join. Matches the launchers' parser.
// Returns empty when the host or room code wouldn't survive that parser.
std::string build_discord_join_secret(const std::string& relay_host, std::uint16_t relay_port,
                                      const std::string& room_code, const std::string& fingerprint = {},
                                      const std::string& password = "");

// A fresh random party id for one session (never derived from the room code).
std::string build_discord_party_id();
// The party id for an online room, the same for everyone in it
std::string discord_room_party_id(const std::string& room, const std::string& host_fingerprint);

std::string build_discord_handshake_json(const std::string& app_id);
std::string build_discord_set_activity_json(const DiscordPresenceState& st, long pid,
                                            const std::string& nonce);
std::string build_discord_clear_activity_json(long pid, const std::string& nonce);

// Asks Discord to send ACTIVITY_JOIN when the player presses Join on a friend's game.
std::string build_discord_subscribe_join_json(const std::string& nonce);
// The room invite (braintumbler://...) in an ACTIVITY_JOIN event. Empty for any other frame, or for a
// secret that isn't a braintumbler:// invite.
std::string discord_join_invite_from_event(const std::string& json);

// Frame: little-endian u32 opcode, u32 length, then JSON.
std::vector<std::uint8_t> encode_discord_frame(DiscordOpcode op, const std::string& json);

// Pulls one whole frame off the front of buf. Returns false when more bytes are needed.
// Sets bad=true for a frame too large to be real (the connection should be dropped).
bool decode_discord_frame(std::vector<std::uint8_t>& buf, DiscordOpcode& op, std::string& json, bool& bad);

// Where the Discord desktop app may listen, in order. Linux covers the native, Flatpak and Snap apps.
std::vector<std::string> discord_ipc_candidate_paths();

// Game-side human labels
std::string discord_mode_label(std::uint8_t game_mode);  // a GameMode value

// ---- Background client ---------------------------------------------------------------------

struct DiscordPresenceSettings {
    std::string app_id;              // empty or invalid: Discord stays off
    bool presence = true;            // show "Playing Brain Tumbler" at all
    bool invites = true;             // add the party and Join button for online rooms
    std::string relay_host;          // from the launcher's config, for the invite
    std::uint16_t relay_port = 27779;
    bool public_listing = true;
};

// How the connection to the Discord app stands
enum class DiscordLink { Off, Waiting, Connected };
// What came of asking Discord to open its invite window. Hidden: the player is invisible in Discord or
// doesn't share their activity, so Discord won't invite anyone.
enum class DiscordInviteResult { Opened, Hidden, Failed };
// Reads Discord's answer to that. Empty for any other message.
std::optional<DiscordInviteResult> discord_invite_result_from_reply(const std::string& json);
std::string build_discord_open_invite_json(long pid, const std::string& nonce);

class DiscordPresence {
public:
    DiscordPresence() = default;
    ~DiscordPresence();
    DiscordPresence(const DiscordPresence&) = delete;
    DiscordPresence& operator=(const DiscordPresence&) = delete;

    void configure(const DiscordPresenceSettings& settings);
    bool enabled() const { return enabled_; }

    // Call every frame; true about once a second, when update() should run.
    bool due(float dt);
    // Builds the current presence and hands it to the background thread.
    void update(const CoopNetworkManager& net, const GameModeManager& gm, const std::string& level_code);

    // Builds the presence the game would show now (exposed for tests).
    DiscordPresenceState compute_state(const CoopNetworkManager& net, const GameModeManager& gm,
                                       const std::string& level_code);

    void submit(const DiscordPresenceState& st);
    // The invite from the last Join the player pressed in Discord, once.
    std::optional<std::string> take_join_invite();
    void shutdown();

    // Connected or not, each time that changes, for the log
    std::optional<DiscordLink> take_link_change();
    DiscordLink link() const { return enabled_ ? link_.load() : DiscordLink::Off; }
    bool invites_on() const { return settings_.presence && settings_.invites; }
    // Asks Discord to open its window for inviting friends and channels to this room. The answer comes
    // from take_invite_result() a moment later.
    void open_invite_window();
    std::optional<DiscordInviteResult> take_invite_result();

private:
    void worker_loop(const std::string& app_id);
    std::optional<std::string> join_invite_; // guarded by mu_

    DiscordPresenceSettings settings_{};
    bool enabled_ = false;
    float accum_ = 1.0f;
    std::int64_t session_start_unix_ = 0;
    std::string party_id_;
    bool was_in_session_ = false;

    std::mutex mu_;
    std::condition_variable cv_;
    std::optional<DiscordPresenceState> pending_;
    bool stop_ = false;
    bool invite_wanted_ = false;                       // guarded by mu_
    std::optional<DiscordInviteResult> invite_result_; // guarded by mu_
    std::atomic<DiscordLink> link_{DiscordLink::Waiting};
    DiscordLink told_link_ = DiscordLink::Off;
    std::thread worker_;
};

} // namespace psycoop
