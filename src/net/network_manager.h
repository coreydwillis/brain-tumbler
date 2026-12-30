#pragma once
#include "net/peer_channel.h"
#include "net/player_id.h"
#include "net/psynet.h"

#include "adapter/engine_adapter.h"
#include "core/ban_list.h"
#include "core/coop_save_store.h"
#include "core/mode_level_transition.h"
#include "core/session.h"
#include "core/shared_options.h"
#include "net/lan_discovery.h"
#include "net/udp_transport.h"
#include "sync/entity_sync.h"
#include "sync/guest_values.h"
#include "sync/interpolator.h"
#include "sync/sync_types.h"

#include <array>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace psycoop {

enum class NetworkRole : std::uint8_t {
    Disconnected = 0,
    Host = 1,
    Client = 2,
};

struct ChatEntry {
    std::uint8_t sender_global_index = 0;
    std::string sender_name;
    std::string text;
    std::uint64_t seq = 0;
};

struct CollectedRecord {
    std::uint8_t collector_index = 0;
    std::string level_code;
    std::string entity_name;
};

struct WorldPortal {
    std::uint8_t owner_index = 0;
    std::string owner_name;
    std::string source_level;
    std::string dest_level;
    Vec3 position{};
    bool active = false;
};

struct TeamCheckpoint {
    std::string level_code;
    std::string owner_name;
    Vec3 position{};
    bool active = false;
};

class PacketReader;

class CoopNetworkManager {
public:
    CoopNetworkManager() = default;

    bool start_host(std::uint16_t port, const std::string& display_name);
    bool start_client(const std::string& host_ip, std::uint16_t host_port, const std::string& display_name);
    bool start_client_via_relay(const std::string& relay_host,
                                std::uint16_t relay_port,
                                const std::string& room_code,
                                const std::string& display_name);
    void configure_relay(const std::string& relay_host,
                         std::uint16_t relay_port,
                         const std::string& room_code);
    // The host key fingerprint from an invite (CODE@relay#FINGERPRINT or ip:port#FINGERPRINT). With it,
    // a client joins only the host the invite came from.
    void set_host_pin(const std::string& pin) { host_pin_ = pin; }
    // Host: the invite to share, with this session's key fingerprint. Empty when not hosting online,
    // and until the relay confirms the room is this host's.
    // It never has the password in it, so it's safe to show, log or write to a file.
    std::string online_invite() const;
    // The same with the password in it, if the host chose that. Only for the clipboard: messages on
    // screen also go to the log.
    std::string online_invite_with_password() const;
    // The room's password for invites, and whether they carry it so friends skip typing it
    void set_invite_password(const std::string& password, bool include) {
        room_password_ = password;
        invites_include_password_ = include;
    }
    void set_invites_include_password(bool on) { invites_include_password_ = on; }
    bool has_room_password() const { return role_ == NetworkRole::Host && !room_password_.empty(); }
    bool invites_include_password() const { return invites_include_password_; }
    // Empty unless invites should carry it
    std::string invite_password() const {
        return has_room_password() && invites_include_password_ ? room_password_ : std::string();
    }
    // The host's key fingerprint: a host's own, or the one a client accepted. Empty until known.
    std::string host_fingerprint() const { return psynet_.fingerprint(); }
    // The same, in the groups that players see and compare
    std::string host_code() const { return PsyNet::readable(psynet_.fingerprint()); }
    // Host: how often this player has been knocked down, so a quick revive can't hide one.
    std::uint32_t down_count(std::uint8_t slot) const { return slot < kMaxPlayers ? down_count_[slot] : 0; }
    bool host_verified() const { return psynet_.host_verified(); }
    // Dedicated server: the host is the authority but not a player. It never sends its own
    // position and reports no level, so no client draws it and nobody treats it as an area host.
    void set_dedicated_server(bool enabled) { dedicated_server_ = enabled; }
    bool dedicated_server() const { return dedicated_server_ && role_ == NetworkRole::Host; }
    // True on the server and on every client of one (the server marks the session).
    bool server_is_dedicated() const;
    // Slot i is a player who counts in modes (connected, and not the dedicated server).
    bool is_mode_player(std::size_t i) const;
    // The level modes centre on: the host's, or the first player's when the host is a server.
    std::string anchor_level() const;
    // The slot whose position anchors arenas: the host, or the first player with a position.
    std::uint8_t anchor_slot() const;
    void configure_lobby_options(const std::string& server_name,
                                 const std::string& password,
                                 bool public_listing = true);
    void leave_multiplayer(EngineAdapter& adapter);
    // The player quit to the game's own main menu: leave the session there, without loading the menu again
    void leave_at_main_menu(EngineAdapter& adapter);
    void stop();

    void tick(EngineAdapter& adapter, float dt_seconds);
    // Call instead of tick() while the game has stopped drawing, so a hosted game can still be found and
    // joined, and nobody is timed out. Doesn't touch the game.
    void tick_without_game(float dt_seconds);

    // Progression, entity, character, warp, and chat helpers
    void publish_saved_progression(const SavedProgression& delta);
    bool publish_entity_state(const EntityState& state);
    bool publish_collected_entity(const std::string& level_code, const std::string& entity_name);
    bool publish_world_event(const WorldEvent& ev);
    std::size_t world_event_count() const { return world_events_.size(); }
    std::vector<CollectedRecord> drain_collected_records() {
        std::vector<CollectedRecord> out;
        out.swap(pending_collected_records_);
        return out;
    }
    void set_local_character(CharacterId character, EngineAdapter* adapter = nullptr);
    bool try_switch_local_character(CharacterId character, EngineAdapter& adapter);
    CharacterId cycle_local_character(EngineAdapter& adapter);
    float character_switch_cooldown_remaining() const { return char_switch_cooldown_sec_; }
    void set_character_switch_cooldown_sec(float seconds) { char_switch_cooldown_duration_sec_ = seconds; }
    bool teleport_to_teammate(EngineAdapter& adapter);
    bool teleport_to_player(const std::string& query, EngineAdapter& adapter);
    bool bring_player_to_host(const std::string& query, EngineAdapter& adapter);
    bool goto_world(const std::string& world_query, EngineAdapter& adapter);
    bool return_to_main_hub(EngineAdapter& adapter);
    bool enter_collective_unconscious(EngineAdapter& adapter);
    bool drop_world_portal(const std::string& dest_query, EngineAdapter& adapter);
    bool close_local_world_portal(EngineAdapter* adapter = nullptr);
    bool enter_world_portal(std::uint8_t owner_slot, EngineAdapter& adapter);
    bool drop_team_checkpoint(EngineAdapter& adapter);
    bool warp_to_team_checkpoint(EngineAdapter& adapter);
    bool clear_team_checkpoint(EngineAdapter* adapter = nullptr);
    std::optional<TeamCheckpoint> active_team_checkpoint() const;
    std::optional<WorldPortal> active_world_portal(std::uint8_t owner_slot) const;
    std::vector<WorldPortal> list_world_portals_in_level(const std::string& level_code) const;
    static std::string serialize_world_portal(const WorldPortal& portal);
    static bool parse_world_portal(std::uint8_t owner_slot, const std::string& raw, WorldPortal& out);
    bool unstuck_local_player(EngineAdapter& adapter);
    float unstuck_cooldown_remaining() const { return unstuck_cooldown_sec_; }
    void set_unstuck_cooldown_sec(float seconds) { unstuck_cooldown_duration_sec_ = seconds; }
    bool is_teleport_blocked_by_mode(std::string* out_mode_label = nullptr) const;
    // The map a round keeps its players on, or empty when they can go anywhere.
    std::string locked_map() const;
    // Says so and returns true if the player can't leave because the story hasn't started
    bool kept_in_waiting_room(EngineAdapter& adapter) const;
    // Every map a round is played on, when there's more than one (Scavenger Hunt). By day, without _NIGHT.
    std::vector<std::string> round_maps() const;
    std::uint8_t find_connected_player_by_name(const std::string& query, bool exclude_self = true) const;
    bool kick_player(const std::string& query, const std::string& reason, EngineAdapter& adapter, bool ban = false);
    std::size_t clear_bans(EngineAdapter* adapter = nullptr);
    bool unban_player(const std::string& name, EngineAdapter* adapter = nullptr);
    void show_bans(EngineAdapter& adapter) const;
    std::size_t ban_count() const { return bans_.size(); }
    const std::vector<Ban>& bans() const { return bans_.all(); }
    // How a host recognizes this player if they come back (player_id.h). The file is made when it's first needed.
    // Without one, this player is someone new each time the game starts.
    void set_player_key_file(const std::filesystem::path& file);
    // A dedicated server keeps its bans here
    void set_server_bans_file(const std::filesystem::path& file) { server_bans_file_ = file; }
    std::string player_id(std::uint8_t slot) const { return slot < kMaxPlayers ? player_ids_[slot] : std::string(); }   // host
    bool lobby_locked() const { return lobby_locked_; }
    void set_lobby_locked(bool locked, EngineAdapter* adapter = nullptr);
    bool local_ready() const;
    bool toggle_local_ready(EngineAdapter& adapter);
    bool summon_all_to_local_level(EngineAdapter& adapter);
    void broadcast_warp(const std::string& level_code, EngineAdapter* adapter = nullptr);
    // Moves a player who is already in the anchor player's level.
    void move_player_to(std::uint8_t target_index, const Vec3& position, EngineAdapter* adapter = nullptr);
    void warp_player_to_level(std::uint8_t target_index, const std::string& level_code, EngineAdapter* adapter = nullptr);
    void send_chat(const std::string& text);
    void send_hud_status(const std::string& text, EngineAdapter* local_feedback = nullptr);
    bool send_whisper(const std::string& target_query, const std::string& text, EngineAdapter& adapter);
    bool send_ping(EngineAdapter& adapter);
    void send_quick_emote(EngineAdapter& adapter);
    bool send_wheel_emote(int slot, EngineAdapter& adapter);
    bool send_tactical_emote(const std::string& emote_id, EngineAdapter& adapter);
    struct EmoteWheelSlotInfo {
        const char* id;
        const char* label;
        const char* chat_msg;
        bool drop_ping;
        bool coop_rally;
    };
    static constexpr int kEmoteWheelCount = 8;
    static const EmoteWheelSlotInfo& emote_wheel_slot(int slot);
    const std::vector<ActivePing>& active_pings() const { return active_pings_; }

    void set_peer_timeout_sec(float seconds) { peer_timeout_sec_ = seconds; }
    void set_host_reconnect_timeout_sec(float seconds) { host_reconnect_timeout_sec_ = seconds; }
    void set_lan_broadcast_enabled(bool enabled) { lan_broadcast_enabled_ = enabled; }
    // Joins the next game as someone new
    void forget_seat() { my_seat_token_.clear(); }

    // Host only. The seat stays the same when a player drops out and comes back. The join is new each time.
    std::uint32_t seat_id(std::uint8_t i) const { return i < kMaxPlayers ? seats_[i].id : 0; }
    std::uint32_t join_id(std::uint8_t i) const { return i < kMaxPlayers ? join_ids_[i] : 0; }

    // Guests can only change the player values listed in sync/guest_values.h, and those a mod here
    // has allowed. False if the value is the host's, or there are too many.
    bool guest_may_set(const std::string& key) const { return is_guest_value(key) || allowed_guest_values_.count(key) != 0; }
    bool allow_guest_value(const std::string& key);
    void clear_allowed_guest_values() { allowed_guest_values_.clear(); }

    bool is_reconnecting_to_host() const { return host_reconnecting_; }
    bool has_no_network() const { return host_reconnecting_ && no_network_sec_ > 0.0f; }   // this computer isn't connected to anything
    void set_network_check(std::function<bool()> check) { has_network_ = std::move(check); }
    float host_reconnect_seconds_left() const {
        if (!host_reconnecting_) return 0.0f;
        const float rem = host_reconnect_limit_sec() - host_reconnect_elapsed_sec_;
        return rem > 0.0f ? rem : 0.0f;
    }
    // Joining the player who hosts next takes longer than trying the same host again
    float host_reconnect_limit_sec() const { return following_host_ ? kFollowHostSec : host_reconnect_timeout_sec_; }
    // Who this player is joining because the host left, or empty
    std::string next_host_name() const { return following_host_ ? next_host_name_ : std::string(); }
    const std::string& last_disconnect_reason() const { return last_disconnect_reason_; }
    bool needs_password_prompt() const { return password_prompt_needed_; }
    const std::string& password_prompt_reason() const { return password_prompt_reason_; }
    bool submit_retry_password(const std::string& password, EngineAdapter& adapter);
    void clear_password_prompt() {
        password_prompt_needed_ = false;
        password_prompt_reason_.clear();
    }
    bool has_password() const { return !password_hash_.empty(); }
    void set_gamemode(const std::string& gamemode) {
        // Party modes grant everything. Save before that happens and detach the
        // slot so switching back cannot write those unlocks into the campaign.
        if (role_ == NetworkRole::Host && gamemode_ == "coop" && !gamemode.empty() &&
            gamemode != "coop" && !coop_save_slot_.empty()) {
            save_coop_progress(nullptr, true);
            keep_story_copy();
            if (last_story_save_ == StorySave::Saved || last_story_save_ == StorySave::NotStarted) {
                coop_save_slot_.clear();
                story_save_ours_ = false;
                story_saved_at_ = 0;
                loaded_from_save_ = false;
            }
        }
        const bool other_mode = gamemode_ != (gamemode.empty() ? "coop" : gamemode);
        gamemode_ = gamemode.empty() ? "coop" : gamemode;
        if (role_ == NetworkRole::Host) {
            session_.global_sync_table().set("gamemode", gamemode_);
            if (other_mode) {
                // What a party mode unlocks isn't part of the story, so guests stop keeping it before that arrives
                story_id_.clear();
                if (gamemode_ == "coop") start_new_story();
                share_story_id();
                flush_dirty_sync_tables();
            }
        }
    }
    void configure_world_entry(bool skip_intro,
                               bool keep_cutscenes,
                               const std::string& start_level,
                               bool unlock_all_powers = false,
                               bool unlock_all_items = false) {
        skip_intro_ = skip_intro;
        keep_cutscenes_ = keep_cutscenes;
        start_level_ = start_level;
        unlock_all_powers_ = unlock_all_powers;
        unlock_all_items_ = unlock_all_items;
    }
    // The brain menu starts sessions from the main menu. While held, the session runs but doesn't load
    // a level yet, so Raz can finish jumping through the door.
    void hold_world_entry(bool held) { world_entry_held_ = held; }
    bool world_entry_held() const { return world_entry_held_; }
    // Connected, but the host is still in the menu or watching the opening movie
    bool waiting_for_host_level() const { return waiting_for_host_level_; }
    // The opening movie is playing inside tick(). Frames drawn meanwhile call tick_without_game.
    bool playing_movie() const { return playing_movie_; }
    // A new co-op story can wait in a room until everyone is ready, then starts for all of them at once.
    void configure_story_wait(bool enabled) { wait_for_players_ = enabled; }
    bool story_waiting() const;
    // Host: starts it without the players who aren't ready
    bool start_story_now(EngineAdapter* adapter = nullptr);
    void configure_hub_portal(bool enabled) {
        hub_warp_portal_ = enabled;
    }
    void configure_interaction_rules(bool player_collision, bool friendly_fire) {
        player_collision_ = player_collision;
        friendly_fire_ = friendly_fire;
    }
    void configure_difficulty(int enemy_damage_pct, int enemy_health_pct, int enemy_speed_pct) {
        enemy_damage_pct_ = (enemy_damage_pct < 0) ? 0 : ((enemy_damage_pct > 400) ? 400 : enemy_damage_pct);
        enemy_health_pct_ = (enemy_health_pct < 50) ? 50 : ((enemy_health_pct > 500) ? 500 : enemy_health_pct);
        enemy_speed_pct_ = (enemy_speed_pct < 50) ? 50 : ((enemy_speed_pct > 250) ? 250 : enemy_speed_pct);
    }
    void configure_physics_modifiers(int gravity_pct, int player_speed_pct) {
        gravity_pct_ = (gravity_pct < 25) ? 25 : ((gravity_pct > 200) ? 200 : gravity_pct);
        player_speed_pct_ = (player_speed_pct < 50) ? 50 : ((player_speed_pct > 250) ? 250 : player_speed_pct);
    }
    void configure_player_scale(int player_scale_pct) {
        player_scale_pct_ = (player_scale_pct < 50) ? 50 : ((player_scale_pct > 175) ? 175 : player_scale_pct);
    }
    void configure_one_hit_ko(bool enabled) {
        one_hit_ko_ = enabled;
    }
    void configure_enemies_attack(bool enabled) {
        enemies_attack_ = enabled;
    }
    void configure_wildlife_rules(bool attack_passive_animals, bool peaceful_aggressive_animals,
                                  bool passive_chosen = true, bool aggressive_chosen = true) {
        attack_passive_animals_ = attack_passive_animals;
        peaceful_aggressive_animals_ = peaceful_aggressive_animals;
        passive_animals_chosen_ = passive_chosen;
        aggressive_animals_chosen_ = aggressive_chosen;
    }
    void configure_shared_options(const SharedOptionValues& values) { shared_options_ = values; }
    void configure_cutscene_character(bool enabled) { cutscene_character_ = enabled; }
    void configure_hud_prefs(bool show_radar, bool compact_hud) {
        show_radar_ = show_radar;
        compact_hud_ = compact_hud;
    }
    void configure_coop_support(bool coop_revive, bool shared_healing, int revive_sec = 3) {
        revive_sec_ = std::clamp(revive_sec, 0, kMaxReviveSec);
        coop_revive_ = coop_revive;
        shared_healing_ = shared_healing;
    }
    void configure_coop_options(bool show_story_intro,
                                bool free_roam_override,
                                const std::string& save_slot,
                                const std::filesystem::path& saves_dir = CoopSaveStore::default_saves_dir()) {
        show_story_intro_ = show_story_intro;
        free_roam_override_ = free_roam_override;
        coop_save_slot_ = CoopSaveStore::sanitize_slot_id(save_slot);
        coop_saves_dir_ = saves_dir;
    }
    bool show_story_intro() const { return show_story_intro_; }
    bool free_roam_override() const { return free_roam_override_; }
    void set_free_roam_override(bool enabled, EngineAdapter* adapter = nullptr);
    bool is_coop_gated() const;
    bool follows_story_host() const {
        return role_ == NetworkRole::Client && connected_ && !server_is_dedicated() && is_coop_gated();
    }
    bool are_all_areas_unlocked() const { return !is_coop_gated(); }
    const std::string& coop_save_slot() const { return coop_save_slot_; }
    bool loaded_from_save() const { return loaded_from_save_; }
    // Saves the story. Not silent is the host asking for it: that finds an empty slot when the story has none.
    bool save_coop_progress(EngineAdapter* adapter = nullptr, bool silent = false);
    // Whether the story is being kept in coop_save_slot(). False with no slot, or when the last save didn't work.
    bool story_has_slot() const {
        return !coop_save_slot_.empty() && last_story_save_ != StorySave::SlotTaken && last_story_save_ != StorySave::Failed;
    }
    // A guest can keep a copy of the story, or bring their own older save of it up to date
    bool can_keep_story() const;
    bool keeping_story() const { return !kept_id_.empty() && kept_id_ == host_story().id; }
    const CoopStory& my_copy() const { return my_copy_; }   // what this computer has of the story. No slot when it has nothing
    std::string story_level_now() const;                    // where the group is
    void toggle_keep_story(EngineAdapter& adapter);
    std::int64_t story_saved_at() const { return story_saved_at_; } // seconds since 1970, or 0 when it hasn't been saved
    bool hub_warp_portal() const { return hub_warp_portal_; }
    void set_hub_warp_portal(bool enabled, EngineAdapter* adapter = nullptr);
    bool unlock_all_powers() const { return unlock_all_powers_; }
    void set_unlock_all_powers(bool enabled, EngineAdapter* adapter = nullptr);
    bool unlock_all_items() const;
    void set_unlock_all_items(bool enabled, EngineAdapter* adapter = nullptr);
    bool player_collision() const;
    void set_player_collision(bool enabled, EngineAdapter* adapter = nullptr);
    bool friendly_fire() const;
    void set_friendly_fire(bool enabled, EngineAdapter* adapter = nullptr);
    int enemy_damage_pct() const;
    int enemy_health_pct() const;
    int enemy_speed_pct() const;
    void set_enemy_difficulty(int damage_pct, int health_pct, int speed_pct, EngineAdapter* adapter = nullptr);
    int gravity_pct() const;
    int player_speed_pct() const;
    void set_physics_modifiers(int gravity_pct, int player_speed_pct, EngineAdapter* adapter = nullptr);
    int player_scale_pct() const;
    void set_player_scale_pct(int scale_pct, EngineAdapter* adapter = nullptr);
    bool one_hit_ko() const;
    void set_one_hit_ko(bool enabled, EngineAdapter* adapter = nullptr);
    bool enemies_attack() const;
    void set_enemies_attack(bool enabled, EngineAdapter* adapter = nullptr);
    bool attack_passive_animals() const;
    void set_attack_passive_animals(bool enabled, EngineAdapter* adapter = nullptr, bool chosen = true);
    bool peaceful_aggressive_animals() const;
    bool passive_animals_chosen() const { return passive_animals_chosen_; }
    bool aggressive_animals_chosen() const { return aggressive_animals_chosen_; }
    void set_peaceful_aggressive_animals(bool enabled, EngineAdapter* adapter = nullptr, bool chosen = true);
    // The rules in core/shared_options.h, by their place in that list
    bool shared_option(std::size_t index) const;
    void set_shared_option(std::size_t index, bool enabled, EngineAdapter* adapter = nullptr);
    // What the shared Lua should do here, as ",name,name,"
    std::string shared_tweak_list() const;
    void start_countdown(int seconds = 3, EngineAdapter* adapter = nullptr);
    int countdown_seconds_left() const;
    // Whether another player takes over when the host leaves. The host's choice.
    void configure_host_migration(bool enabled) { host_migration_ = enabled; }
    bool host_migration() const;
    void set_host_migration(bool enabled, EngineAdapter* adapter = nullptr);
    // Whether the host wants players to see the rules pop-up (src/ui/game_rules.h)
    void configure_rules_popup(bool enabled) { rules_popup_ = enabled; }
    bool rules_popup() const;
    void set_rules_popup(bool enabled, EngineAdapter* adapter = nullptr);
    // Shows the pop-up to everyone now, also when it's off. Each time counts one up.
    void show_rules_to_everyone();
    std::int64_t rules_shown() const;
    // This player became the host after the last one left, and the room hasn't been closed since.
    bool took_over() const { return took_over_; }
    std::uint32_t takeovers() const { return takeovers_; }   // goes up each time, so others can notice
    // Who was in the room when this player took over, with their synced values.
    struct FormerPlayer { std::string name; SyncTable values; };
    const std::vector<FormerPlayer>& former_players() const { return former_players_; }

    bool coop_revive() const;
    void set_coop_revive(bool enabled, EngineAdapter* adapter = nullptr);
    // How long a rescuer has to stay close to a downed player. 0 revives them at once.
    static constexpr int kMaxReviveSec = 5;
    int revive_sec() const;
    void set_revive_sec(int seconds, EngineAdapter* adapter = nullptr);
    bool shared_healing() const;
    void set_shared_healing(bool enabled, EngineAdapter* adapter = nullptr);
    void set_keep_cutscenes(bool keep, EngineAdapter* adapter = nullptr);
    // Boss Rush always plays the levels' own scenes, because they bring in the bosses and start the fights
    // None play in the co-op waiting room.
    bool scenes_play() const;
    bool photo_mode() const { return photo_mode_; }
    void set_photo_mode(bool enabled, EngineAdapter* adapter = nullptr);
    bool show_radar() const { return show_radar_; }
    void set_show_radar(bool enabled, EngineAdapter* adapter = nullptr);
    bool compact_hud() const { return compact_hud_; }
    void set_compact_hud(bool enabled, EngineAdapter* adapter = nullptr);
    bool is_spectating() const { return spectate_target_slot_ != 0xFF; }
    std::uint8_t spectate_target_slot() const { return spectate_target_slot_; }
    std::string spectate_target_name() const;
    bool toggle_spectate(EngineAdapter& adapter, const std::string& target_query = "");
    void stop_spectate(EngineAdapter* adapter = nullptr, bool restore_position = true);
    // Shows a player from behind for a moment, then puts this one back.
    static constexpr float kGlimpseSec = 3.0f;
    bool is_glimpsing() const { return glimpse_sec_ > 0.0f; }
    bool glimpse(EngineAdapter& adapter, std::uint8_t target);
    bool is_spectate_allowed_by_mode(std::string* out_mode_label = nullptr) const;
    bool relay_enabled() const { return relay_enabled_; }
    // The relay accepted this host's room (a TAKEN or rejected code never sets it)
    bool relay_registered() const { return relay_registered_; }
    const std::string& room_code() const { return relay_room_code_; }

    NetworkRole role() const { return role_; }
    bool is_connected() const { return connected_; }
    std::uint8_t local_global_index() const { return local_global_index_; }
    CharacterId local_character() const { return local_character_; }
    std::uint16_t local_port() const { return transport_.local_port(); }

    CoopSession& session() { return session_; }
    const CoopSession& session() const { return session_; }
    const SavedProgression& saved_progression() const { return saved_; }
    const EntitySyncStore& entity_store() const { return entity_store_; }
    const std::vector<ChatEntry>& chat_log() const { return chat_log_; }
    std::uint64_t chat_rate_limited_drop_count() const { return chat_rate_limited_drops_; }
    std::uint64_t ping_rate_limited_drop_count() const { return ping_rate_limited_drops_; }

    const PlayerState& latest_player_state(std::uint8_t global_index) const {
        return latest_states_.at(global_index);
    }
    bool has_player_state(std::uint8_t global_index) const {
        if (global_index >= kMaxPlayers) return false;
        if (global_index == local_global_index_) return local_state_valid_for_level_;
        return interpolators_[global_index].has_state();
    }
    // The previous level can remain visible while the game is loading the next one.
    bool local_gameplay_ready() const;

    // The character others see: a Seeker can be a Censor, and otherwise it's the player's own
    CharacterId effective_character_for_player(std::uint8_t global_index) const;

private:
    void handle_datagram(const ReceivedDatagram& dgram, EngineAdapter& adapter);
    // Where a new story is, shared by the host as "storyStart"
    enum class StoryStart : std::int64_t { None = 0, Waiting = 1, Starting = 2, Started = 3 };
    StoryStart story_start() const;
    void set_story_start(StoryStart value);
    std::string story_level() const;
    bool teleport_to_slot(std::uint8_t target, EngineAdapter& adapter);
    bool story_host_leads_travel(EngineAdapter& adapter) const;
    void tick_story_wait(EngineAdapter& adapter, const std::string& current_level, float dt);
    void begin_story(EngineAdapter& adapter);
    void warp_to_story(EngineAdapter& adapter);
    void stage_story(EngineAdapter& adapter);
    void cleanup_to_main_menu(EngineAdapter& adapter, const std::string& hud_message, const std::string& sound_cue,
                              bool load_menu = true);
    void handle_relay_control(const std::string& text, EngineAdapter& adapter);
    void send_relay_register();
    void register_room(const std::string& proof = "");
    void tell_not_listed(const char* why, EngineAdapter& adapter); // once for each room
    bool may_list_publicly() const; // on the server in use. See net/public_listing.h
    // Keep a hosted game findable, online and on the local network
    void tick_relay_room(EngineAdapter& adapter, float dt_seconds);
    void tick_lan_beacon(float dt_seconds);
    bool waiting_for_code() const;
    void send_packet_to_host(const std::vector<std::uint8_t>& bytes);
    // Straight onto the network, for the handshake and goodbyes
    // Both return true when the packet went through the relay.
    PsyNet::Sent send_now_to_host(const std::vector<std::uint8_t>& bytes, bool allow_relay = true);
    PsyNet::Sent send_now_to_peer(std::uint8_t peer_index, const std::vector<std::uint8_t>& bytes, bool allow_relay = true);
    void send_packet_to_peer(std::uint8_t peer_index, const std::vector<std::uint8_t>& bytes);
    void send_handshake_hello();
    void send_keepalive();
    void send_level_change(const std::string& level_code);
    void send_local_snapshot(const PlayerState& state);
    void send_sync_snapshot_to_peer(std::uint8_t target_index);
    void send_level_entities_to_peer(std::uint8_t target_index, const std::string& level_code);
    void send_world_events_to_peer(std::uint8_t target_index);
    void send_collected_to_peer(std::uint8_t target_index);
    static std::string world_event_dedup_key(const WorldEvent& ev);
    static bool sanitize_world_event(WorldEvent& ev);
    bool host_accepts_world_event(std::uint8_t sender, const WorldEvent& ev);
    void flush_dirty_sync_tables();
    void check_peer_timeouts(EngineAdapter& adapter);
    void rejoin_host(EngineAdapter& adapter, double unsure_since);
    struct DroppedPeer { Endpoint at; std::uint32_t nonce = 0; double since = 0.0, told = 0.0; };
    std::vector<DroppedPeer> dropped_;
    void remember_dropped(std::uint8_t slot);
    void tell_dropped(const Endpoint& from);
    void disconnect_peer(std::uint8_t peer_index, EngineAdapter& adapter, bool notify_others);
    void broadcast_from_host(const std::vector<std::uint8_t>& bytes, std::uint8_t exclude_index = 0xFF);
    void broadcast_same_level_from_host(const std::vector<std::uint8_t>& bytes,
                                        const std::string& level_code,
                                        std::uint8_t exclude_index);
    void choose_next_host();
    // Follows the player the host chose, or becomes the host if that's this player.
    bool move_to_next_host(EngineAdapter& adapter);
    void become_host(EngineAdapter& adapter);
    bool look_for_lost_host(EngineAdapter& adapter, float dt);
    bool wait_for_network(EngineAdapter& adapter, float dt);
    void keep_story_after_takeover(EngineAdapter& adapter);
    void keep_story_copy();
    std::filesystem::path saves_dir() const { return coop_saves_dir_.empty() ? CoopSaveStore::default_saves_dir() : coop_saves_dir_; }
    // The host shares which story this is, the room it's played in, and when it was saved before that
    struct SharedStory { std::string id, session; std::int64_t base = 0; };
    SharedStory host_story() const;
    void start_new_story();
    void share_story_id();
    void fill_story(CoopSaveData& data) const;
    bool write_kept_story();
    void tick_kept_story(EngineAdapter& adapter);
    void tick_newer_copies(EngineAdapter& adapter);
    bool copy_is_newer() const;
    std::string story_id_, story_session_, story_with_;
    std::int64_t story_base_ = 0;
    std::string kept_id_;             // the story this guest keeps a copy of, until they leave
    CoopStory my_copy_;
    std::string copy_checked_;        // the shared story that my_copy_ was looked up for
    bool kept_story_whole_ = false;   // everything from the host has arrived
    bool replace_asked_ = false;
    std::array<std::string, kMaxPlayers> told_copy_{};
    bool alone() const;
    void adopt_host_rules();
    void push_chat_entry(std::uint8_t sender_global_index, std::string sender_name, std::string text);
    static void merge_saved(SavedProgression& dst, const SavedProgression& src);
    static void clamp_saved_progression(SavedProgression& p);

    UdpTransport transport_;
    PsyNet psynet_;
    bool ice_active_ = false;
    LanDiscovery lan_discovery_;
    CoopSession session_;
    SavedProgression saved_{};

    // One purse for everyone. The host's count is in saved_. Each game keeps the sum of what its player found and
    // spent, and sends that, so a message that's lost or arrives twice changes nothing. The host remembers how much
    // of each sum it has counted, and shares that too: a player who takes over goes on from there.
    using PurseCount = std::array<std::int32_t, 4>;
    struct PurseAccount { std::uint32_t id = 0; PurseCount sum{}; };
    static constexpr std::size_t kMaxPurseAccounts = 64;
    std::vector<PurseAccount> purse_accounts_;               // the one that changed last is at the end
    std::array<std::uint32_t, kMaxPlayers> purse_ids_{};     // the host: whose account each player has
    PurseAccount purse_mine_{};
    PurseCount purse_seen_{};      // what the game had at the last look
    bool purse_known_ = false;
    bool purse_asked_ = false;     // the game was given the amounts in this level
    bool purse_placed_ = false;    // and has them
    bool purse_changed_ = false;   // still to be sent
    float purse_settle_sec_ = 0.0f;
    float purse_send_sec_ = 0.0f;
    std::string purse_level_;
    void reset_purse();
    void tick_purse(EngineAdapter& adapter, const std::string& level, bool playing, float dt);
    void send_purse(std::uint8_t to_player = 0xFF);
    void receive_purse(PacketReader& r, std::uint8_t sender);
    bool count_purse(const PurseAccount& account);
    PurseCount shared_purse() const;
    EntitySyncStore entity_store_;

    NetworkRole role_ = NetworkRole::Disconnected;
    bool connected_ = false;
    bool lan_broadcast_enabled_ = true;
    bool skip_intro_ = false;
    bool world_entry_held_ = false;
    bool waiting_for_host_level_ = false;
    bool playing_movie_ = false;
    bool wait_for_players_ = false;
    bool story_was_waiting_ = false;     // this player has been in the waiting room
    bool story_begun_ = false;           // this player has started the story, or joined after it started
    bool story_countdown_ = false;
    bool story_start_now_ = false;
    std::string story_pending_level_;    // on the way there from the waiting room
    float story_pending_sec_ = 0.0f;
    float story_wait_sec_ = 0.0f;
    std::string follow_story_level_;
    float follow_story_sec_ = 0.0f;
    std::string told_next_level_;     // the host's next level, as shown to this player
    std::string loading_level_;       // what this game was asked to load
    double host_moved_at_ = 0.0;      // when the host's last position arrived
    std::string asked_level_;         // what the host's own game was asked to load, and for how long
    float asked_level_sec_ = 0.0f;
    std::string last_played_level_;      // the last level that wasn't a menu
    bool keep_cutscenes_ = true;
    bool scenes_sent_ = true;            // what the game was last told
    bool unlock_all_powers_ = false;
    bool unlock_all_items_ = false;
    bool player_collision_ = false;
    bool friendly_fire_ = false;
    int enemy_damage_pct_ = 100;
    int enemy_health_pct_ = 100;
    int enemy_speed_pct_ = 100;
    int gravity_pct_ = 100;
    int player_speed_pct_ = 100;
    bool host_migration_ = true;
    bool rules_popup_ = true;
    bool took_over_ = false;
    std::uint32_t takeovers_ = 0;
    std::vector<FormerPlayer> former_players_;
    float next_host_accum_ = 1.0f;
    static constexpr float kFollowHostSec = 50.0f;
    std::string next_host_name_;
    bool following_host_ = false;     // the host left, and this player is joining the next one
    float takeover_wait_sec_ = 0.0f;  // how long this new host has waited for the room code
    Endpoint lost_host_{};            // whose place this player took on a LAN, while it may still be there
    std::string lost_host_key_;
    std::unique_ptr<PsyNet> lost_host_link_;   // asks it for proof that it's the same one
    void forget_lost_host();
    float lost_host_accum_ = 0.0f;
    static constexpr float kLostHostSec = 300.0f;   // as long as the last host keeps this player's place
    float took_over_for_sec_ = 0.0f;
    bool story_kept_ = true;          // whether the story after taking over has a slot, or doesn't need one
    float no_network_sec_ = 0.0f;
    float network_check_accum_ = 0.0f;
    std::function<bool()> has_network_;
    bool coop_revive_ = true;
    int revive_sec_ = 3;
    bool shared_healing_ = true;
    std::string last_published_boss_hud_;
    std::string last_published_hit_by_;
    bool hub_warp_portal_ = true;
    bool show_story_intro_ = true;
    bool story_intro_played_ = false;
    bool free_roam_override_ = false;
    bool loaded_from_save_ = false;
    bool story_save_ours_ = false;   // this session loaded or made the story save, so it may write over it
    std::string coop_save_slot_;
    enum class StorySave { NotStarted, Saved, NoStory, NoSlot, SlotTaken, Failed };
    StorySave write_story(bool asked);
    void tell_story_save(StorySave result, EngineAdapter& adapter);
    StorySave last_story_save_ = StorySave::NotStarted;
    StorySave told_story_save_ = StorySave::NotStarted;
    std::int64_t story_saved_at_ = 0;
    static constexpr float kStoryAutosaveSec = 60.0f;
    float story_unsaved_sec_ = 0.0f;
    std::filesystem::path coop_saves_dir_;
    bool intro_warp_sent_ = false;
    bool client_joined_host_level_ = false;
    bool status_announced_ = false;
    bool cutscene_character_ = true;
    bool local_character_applied_ = false;
    float intro_retry_accum_ = 0.0f;
    float client_join_wait_sec_ = 0.0f;
    // Tells the others where the host is going before the host's own load, and shows it to a player who'll follow
    void tick_next_level(EngineAdapter& adapter, const std::string& current_level, const std::string& host_level,
                         const std::string& host_name, float dt);
    std::string host_next_level() const;
    std::string host_loading_level() const;
    bool ahead_of_host() const;
    bool is_same_level(const std::string& code, const std::string& loaded) const;
    void warp_and_track_level(EngineAdapter& adapter, const std::string& level_code);
    std::string normalize_observed_level(const std::string& raw_level);

    std::string start_level_ = "CAMA";
    std::string active_night_level_;
    std::string active_night_base_;
    std::string gamemode_ = "coop";
    bool relay_enabled_ = false;
    std::optional<std::chrono::steady_clock::time_point> relay_asked_; // when the room was last registered
    bool relay_proving_ = false;        // asked for a proof of this address, and has no answer yet
    std::optional<std::chrono::steady_clock::time_point> relay_proof_asked_; // the first time for this room
    bool relay_registered_ = false;
    bool relay_register_blocked_ = false;
    std::string relay_host_secret_;     // returned by PsyNet 2.8+ in REGISTERED; optional for older servers
    bool signature_required_ = false;   // the server lists only rooms that official releases signed
    bool told_not_listed_ = false;
    bool relay_answered_ = false;       // the PsyNet server has said anything about this room
    float relay_unanswered_sec_ = 0.0f; // since hosting started. Negative once the player has been told
    std::array<std::uint32_t, kMaxPlayers> down_count_{};
    bool host_link_ready_ = false;      // client: the encrypted link to the host is open
    Endpoint relay_endpoint_{};
    std::string relay_room_code_;
    std::string relay_host_name_;
    std::string host_pin_;   // from the invite
    std::string link_pin_;   // the host this session holds to. It changes with the host.
    std::string server_name_;
    std::string password_hash_;
    bool public_listing_ = true;
    bool dedicated_server_ = false;
    bool lobby_locked_ = false;
    std::string room_password_;
    bool invites_include_password_ = false;
    BanList bans_;
    RoomKey room_key_;                 // host
    std::string room_proof_, room_proof_for_;   // the room key's signature, and the host key it's for
    std::array<std::string, kMaxPlayers> player_ids_{};   // host: empty for someone who sent none
    std::filesystem::path server_bans_file_;
    // The next host gets the bans again when they change, or when it's someone else's turn
    std::uint32_t bans_version_ = 1;
    std::uint32_t sent_bans_version_ = 0, sent_bans_to_ = 0;
    static constexpr std::size_t kMaxSentBans = 200;   // the newest
    RoomKey next_room_key_;            // guest: from the host, in case this player is next
    BanList next_bans_;
    std::filesystem::path player_key_file_;
    std::string player_secret_;
    std::string host_room_;            // guest: the key of the room it's joining, once checked
    const std::string& player_secret();
    const std::string& room_proof();
    void load_server_bans();
    void save_server_bans(EngineAdapter* adapter);
    void bans_changed(EngineAdapter* adapter);
    void send_bans_to_next_host(std::uint8_t slot);
    void receive_room_bans(PacketReader& r);
    bool may_check_player(const Endpoint& from);
    bool host_reconnecting_ = false;
    float host_reconnect_elapsed_sec_ = 0.0f;
    float host_reconnect_timeout_sec_ = 8.0f;
    std::string last_disconnect_reason_;
    float relay_heartbeat_accum_ = 0.0f;
    std::uint8_t local_global_index_ = 0;
    CharacterId local_character_ = CharacterId::Raz;
    std::string local_name_;
    std::string last_local_level_;
    ModeLevelTransition mode_level_transition_;
    std::vector<WorldEvent> mode_story_snapshot_;
    EntitySyncStore mode_entity_snapshot_;
    std::unordered_map<std::string, WorldEvent> mode_world_snapshot_;
    std::vector<std::string> mode_order_snapshot_;
    std::deque<WorldEvent> mode_unsent_snapshot_;
    SavedProgression mode_coop_progress_;
    bool mode_coop_all_powers_ = false;
    bool mode_coop_all_items_ = false;
    bool mode_story_saved_ = false;
    bool mode_transfer_active_ = false;
    bool mode_transfer_ready_ = false;
    bool mode_transfer_has_progress_ = false;
    SavedProgression mode_transfer_progress_;
    void send_mode_story_snapshot();
    std::string mode_reload_level_;
    float mode_reload_sec_ = 0.0f;
    bool mode_reload_saw_loading_ = false;
    bool mode_reload_returning_ = false;

    Endpoint host_endpoint_{};   // the encrypted link to the host (PsyNet), and the same for each peer below
    Endpoint host_address_{};    // direct games: where the host was when this link was started
    Endpoint host_address() const;
    bool open_host_link();
    void receive_direct(const ReceivedDatagram& dgram);
    void refuse_older_version(const ReceivedDatagram& dgram);
    std::string join_proof(const std::string& kind, const std::string& challenge, const std::string& secret) const;
    std::array<Endpoint, kMaxPlayers> peer_endpoints_{};
    std::array<std::uint32_t, kMaxPlayers> peer_client_nonces_{};
    std::array<std::string, kMaxPlayers> peer_requested_names_{}; // before a "(2)" was added; bans check this
    std::uint32_t local_client_nonce_ = 0;
    // A joiner gets a random value first, and has a place only once it sends it back.
    std::string join_challenge(const Endpoint& from, std::uint32_t client_nonce, int periods_ago = 0);
    std::string challenge_secret_;   // host
    std::string host_challenge_;     // client: from the host it's joining
    // A player who drops out proves with their token that a place was theirs. The host keeps it for a while.
    // The token itself is never sent (PsyNet::make_token).
    struct Seat {
        std::string token;
        std::string token_key, token_reply;   // the joiner's key, and the answer that gives it the token
        std::uint32_t id = 0;        // the same when they come back
        std::uint8_t slot = 0;
        double left_sec = 0.0;
    };
    static constexpr double kSeatSec = 300.0;
    std::array<Seat, kMaxPlayers> seats_{};
    std::vector<Seat> left_seats_;
    std::uint32_t next_seat_id_ = 1;
    std::array<std::uint32_t, kMaxPlayers> join_ids_{};
    std::uint32_t next_join_id_ = 1;
    // Each challenge gives a place once. These are the used ones, for as long as they'd still be accepted.
    std::deque<std::pair<std::string, double>> used_challenges_;
    std::string my_seat_token_;
    PsyNet::TokenKey my_token_key_;
    bool local_state_valid_for_level_ = false;
    bool pending_mid_round_notice_ = false;
    std::uint64_t next_chat_seq_ = 1;
    std::array<PuppetInterpolator, kMaxPlayers> interpolators_{};
    std::array<PlayerState, kMaxPlayers> latest_states_{};
    std::array<bool, kMaxPlayers> spawned_puppets_{};
    std::array<bool, kMaxPlayers> puppet_low_hp_{};
    std::array<CharacterId, kMaxPlayers> spawned_puppet_chars_{};
    std::array<double, kMaxPlayers> peer_last_heard_sec_{};
    std::array<float, kMaxPlayers> low_hp_alert_cooldown_{};
    std::array<double, kMaxPlayers> peer_chat_window_start_sec_{};
    std::unordered_set<std::string> allowed_guest_values_;
    std::array<int, kMaxPlayers> peer_chat_window_count_{};
    std::array<double, kMaxPlayers> peer_ping_window_start_sec_{};
    std::array<int, kMaxPlayers> peer_ping_window_count_{};
    std::uint64_t chat_rate_limited_drops_ = 0;
    std::uint64_t ping_rate_limited_drops_ = 0;
    std::uint8_t last_teleport_target_ = 0xFF;
    std::uint8_t pending_arrival_target_ = 0xFF;
    std::string pending_arrival_level_;
    float pending_arrival_timeout_sec_ = 0.0f;
    std::uint8_t quick_emote_cursor_ = 0;

    // A float stops counting frames after a few days, which a dedicated server can reach.
    double elapsed_sec_ = 0.0;
    float char_switch_cooldown_sec_ = 0.0f;
    float char_switch_cooldown_duration_sec_ = 2.5f;
    float coop_rally_cooldown_sec_ = 0.0f;
    float emote_voice_cooldown_sec_ = 0.0f;
    float unstuck_cooldown_sec_ = 0.0f;
    float unstuck_cooldown_duration_sec_ = 10.0f;
    float peer_timeout_sec_ = 8.0f;
    float snapshot_accum_ = 0.0f;
    float npc_sync_accum_ = 0.0f;
    float progression_poll_accum_ = 0.0f;
    float keepalive_accum_ = 0.0f;
    float lan_beacon_accum_ = 0.0f;
    float handshake_retry_accum_ = 0.0f;
    float initial_connect_elapsed_sec_ = 0.0f;
    float initial_connect_timeout_sec_ = 15.0f;
    bool relay_notfound_warned_ = false;
    bool room_busy_ = false;   // the server has no join slot left for this internet connection
    struct AuthFailureWindow {
        int count = 0;
        double window_start_sec = 0.0;
    };
    std::unordered_map<std::string, AuthFailureWindow> auth_failures_;
    double password_checks_ = 5.0, password_checks_at_ = 0.0;   // while there are many wrong ones
    AuthFailureWindow wrong_passwords_;   // from everyone together: a new connection has a new id
    std::vector<ChatEntry> chat_log_;
    std::vector<ActivePing> active_pings_;
    std::vector<std::string> pending_local_hud_;
    std::vector<std::string> pending_local_status_;
    std::vector<CollectedRecord> pending_collected_records_;
    // Per-sender limits on what a client may push into everyone's game and the co-op save.
    struct SenderBudget {
        float tokens = 0.0f;
        double last_sec = -1.0;
    };
    std::array<SenderBudget, kMaxPlayers> world_event_budget_{};
    std::unordered_map<std::string, SenderBudget> player_check_budget_;   // by link
    std::array<SenderBudget, kMaxPlayers> combat_event_budget_{};
    std::array<SenderBudget, kMaxPlayers> collect_budget_{};
    // The host repeats these to every player, so each sender may only cause so many.
    enum FloodKind : std::size_t {
        kFloodHello, kFloodLevel, kFloodCharacter, kFloodSaved, kFloodPortal, kFloodSync,
        kFloodSnapshot, kFloodNpc, kFloodEntity, kFloodPurse, kFloodKinds
    };
    std::array<std::array<SenderBudget, kFloodKinds>, kMaxPlayers> flood_budget_{};
    bool within_flood_limit(std::uint8_t sender, FloodKind kind);

    // Bundled, acknowledged delivery per peer (a client uses slot 0, its host).
    std::array<PeerChannel, kMaxPlayers> channels_{};
    std::array<bool, kMaxPlayers> peer_mode_story_transfer_{};
    bool mode_story_transfer_supported_ = false;
    std::array<std::deque<PeerChannel::Bytes>, kMaxPlayers> legacy_pending_{};
    std::array<bool, kMaxPlayers> legacy_overflow_{};
    float relay_send_tokens_ = 0.0f;
    std::uint8_t flush_start_ = 1;
    std::uint8_t broadcast_start_ = 0;
    void flush_channels(EngineAdapter& adapter, float dt);
    void new_client_nonce();
    std::string unique_player_name(const std::string& name, std::uint8_t slot) const;
    static bool take_sender_budget(SenderBudget& b, float capacity, float per_sec);
    std::unordered_map<std::string, WorldEvent> world_events_;
    std::vector<std::string> world_event_order_;
    bool keep_world_event(const WorldEvent& ev);
    // A guest's story changes that still have to go out: held back to stay under the host's limit, or made
    // while the connection was gone. Only the last change to each thing is kept.
    std::deque<WorldEvent> unsent_world_events_;
    struct SentEvent { WorldEvent event; double at = 0.0; };
    std::deque<SentEvent> sent_world_events_;   // the last few seconds, in case the host never got them
    SenderBudget own_event_budget_{};
    void queue_world_event(const WorldEvent& ev);
    bool world_event_waiting(const std::string& dkey) const;
    void drop_waiting_world_event(const std::string& dkey);
    void send_waiting_world_events();
    void requeue_lost_world_events(double unsure_since);
    bool story_full_told_ = false;
    void tell_story_full(const std::string& text);
    // Set from joining until everything that happened before has arrived
    bool catching_up_ = false;
    bool rejoined_ = false;   // the last join was back into the same game
    float catch_up_sec_ = 0.0f;
    int caught_up_with_ = 0;
    bool story_received() const;
    static std::string readable_name(const std::string& name);
    bool password_prompt_needed_ = false;
    std::string password_prompt_reason_;
    bool retry_via_relay_ = false;
    std::string retry_host_ip_;
    std::uint16_t retry_host_port_ = 27777;
    std::string retry_relay_host_;
    std::uint16_t retry_relay_port_ = 27779;
    std::string retry_room_code_;
    std::string retry_display_name_;
    bool retry_skip_intro_ = false;
    bool photo_mode_ = false;
    bool show_radar_ = true;
    bool compact_hud_ = false;
    int player_scale_pct_ = 100;
    bool one_hit_ko_ = false;
    bool enemies_attack_ = true;
    bool attack_passive_animals_ = true;
    bool peaceful_aggressive_animals_ = false;
    bool passive_animals_chosen_ = false;
    bool aggressive_animals_chosen_ = false;
    SharedOptionValues shared_options_{};
    std::string pending_spawn_voice_cues_;
    float pending_spawn_voice_delay_sec_ = 0.0f;
    bool countdown_active_ = false;
    float countdown_remaining_sec_ = 0.0f;
    float countdown_go_hold_sec_ = 0.0f;
    int last_published_countdown_ = -1;
    bool pending_cu_entry_ = false;
    float pending_cu_delay_sec_ = 0.0f;
    float pending_cu_timeout_sec_ = 0.0f;
    int pending_cu_attempts_ = 0;
    std::uint8_t spectate_target_slot_ = 0xFF;
    Vec3 spectate_saved_pos_{};
    float glimpse_sec_ = 0.0f;
    std::string spectate_saved_level_;
};

} // namespace psycoop
