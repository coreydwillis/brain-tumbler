#pragma once

#include "adapter/engine_adapter.h"
#include "net/network_manager.h"
#include "core/local_play_history.h"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace psycoop {

enum class GameMode : std::uint8_t {
    Coop = 0,
    HideAndSeek = 1,
    FigmentHunt = 2,
    KingOfTheMind = 3,
    MentalRace = 4,
    BossRush = 5,
    PsychicCrown = 6,
    FloorIsLava = 7,
    FreezeTag = 8,
    HotPotato = 9,
    BattleRoyale = 10,
    FreeRoam = 11,
    CaptureBrain = 12,
    ScavengerHunt = 13,
    WebBusters = 14,
    Custom = 15,   // last; registered by a mod; the synced mode name is "mod_<id>"
};

// A place for a cobweb in Web Busters
struct WebSpot {
    Vec3 pos{};
    Vec3 turn{};            // how one on a wall is turned
    bool on_wall = false;   // the others turn to whoever looks at them
};

struct GameModeInfo {
    std::string id;      // the synced name, such as "hot_potato"
    std::string name;    // what players see
    std::string blurb;   // one line on how to win
};

// A game mode registered by a mod. It runs on the host only. Players see its name, text and
// scores through the synced tables, so they don't need the mod.
struct CustomMode {
    enum class Event { Start, Tick, End };
    std::string id;      // "mod_<id>"
    std::string name;
    std::string blurb;
    float round_sec = 180.0f;       // 0 = no time limit
    std::int64_t score_goal = 0;    // 0 = none
    int min_players = 2;
    std::string mod_id;
    // Returns false when the mod's code failed, which stops the round.
    std::function<bool(Event, CoopNetworkManager&, EngineAdapter*, float dt)> run;
};

// A number the host can change for one mode with /modeset.
struct ModeSetting {
    const char* key;
    GameMode mode;
    const char* label;
    const char* unit;
    float min, max, step, standard;
};

// Binary-verified Psychonauts EPsiPower enum IDs (used with MapPowerToButton & EnablePower)
enum class PsiPowerId : int {
    None         = -1,
    Levitation   = 0,  // kPOWER_LEVITATION
    Telekinesis  = 1,  // kPOWER_TELEKINESIS
    Invisibility = 2,  // kPOWER_INVISIBILITY
    Pyrokinesis  = 3,  // kPOWER_FIRESTARTING
    Clairvoyance = 4,  // kPOWER_CLAIRVOYANCE
    Confusion    = 5,  // kPOWER_CONFUSION
    Shield       = 6,  // kPOWER_SHIELD
    PsiBlast     = 7,  // kPOWER_PSIBLAST
};

struct ModePowerLoadout {
    PsiPowerId primary = PsiPowerId::Levitation;  // Slot 1: RT / RMB (kQUICKPICK_TRIGR = 2)
    PsiPowerId slot2   = PsiPowerId::PsiBlast;    // Slot 2: E / White (kQUICKPICK_WHITE = 1)
    PsiPowerId slot3   = PsiPowerId::Telekinesis; // Slot 3: Q / Black (kQUICKPICK_BLACK = 0)
    const char* role_label = "Default";
};

enum class MeritId : std::uint8_t {
    FirstCatch = 0,
    CrownThief = 1,
    Untouchable = 2,
    MindDuelist = 3,
    MindCollector = 4,
    PsychicChampion = 5,
    PsychicMedic = 6,
    AstralSprinter = 7,
    BossSlayer = 8,
    CampLegend = 9,
};

struct PsychicMeritDef {
    MeritId id;
    const char* slug;
    const char* title;
    const char* description;
};

struct BossRushStage {
    const char* level_code;
    const char* boss_title;
    const char* next_level = "";   // where beating the boss leads, if the game goes there by itself
};

enum class RoundState : std::int64_t {
    Waiting = 0,
    Hiding  = 1,
    Active  = 2,
    Ended   = 3,
};

struct GameModeRules {
    float hide_time_sec = 20.0f;           // Hide & Seek hiding duration (5..120s)
    float round_time_sec = 180.0f;         // Active round length (30..600s)
    bool caught_join_seekers = true;       // Hide & Seek: caught Hiders become Seekers over time
    int initial_seekers = 1;               // Starting Seekers / Alpha Censors (1..3)
    std::string seeker_start_map = "CAMA"; // Seeker starting/holding map (defaults to Main Hub CAMA)
    std::int64_t score_goal = 200;         // Target score for Figment Hunt / King of the Mind
    int match_wins = 0;                    // First to this many round wins takes the match (0 = off)
    int auto_start_players = 0;            // Rounds start by themselves with this many players (0 = the host starts them)
    int round_break_sec = 30;              // Time between rounds (0 = the host starts each round)
};

// Host-authoritative gamemode engine built directly on gGlobalSyncTable & gPlayerSyncTable
// for every built-in mode.
class GameModeManager {
public:
    static constexpr int kRaceCheckpointCount = 5;
    static constexpr int kKothZoneCount = 5;
    static constexpr int kBossRushStageCount = 7;
    static constexpr int kMeritCount = 10;
    static constexpr std::size_t kMaxCustomModes = 16;

    enum SettingId : int { PotatoFuse, PotatoShrink, KothMove, LavaRise, LavaRest, LavaTime,
                           ZoneStart, ZoneEnd, CrownStep, HuntMaps, PotatoPass, RaceLaps,
                           BossCount, BossLives, BossPick, KothTeams = BossPick + kBossRushStageCount,
                           CrownTeams, BrainGoal, ScavItems, RoyaleHits, RoyaleTeams, HideCensors,
                           HideSight, RaceAir, WebCount, WebMaps, ScavMarkers, ScavSamePlaces, kSettingCount };
    static const std::array<ModeSetting, kSettingCount>& mode_settings();
    float setting(SettingId id) const { return settings_[id]; }
    // Clamped to the setting's range. Changes the next round, or the current one where it can.
    void set_setting(CoopNetworkManager& net, SettingId id, float value);

    static constexpr std::size_t kBuiltinModes = static_cast<std::size_t>(GameMode::Custom);
    static const std::array<GameModeInfo, kBuiltinModes>& builtin_modes();   // in GameMode order
    // The order lists show them in: Free-Roam Hangout first, then GameMode order. Row to GameMode and back.
    static std::size_t mode_at_row(std::size_t row) {
        constexpr auto first = static_cast<std::size_t>(GameMode::FreeRoam);
        return row == 0 ? first : row <= first ? row - 1 : row;
    }
    static std::size_t row_of_mode(std::size_t mode) {
        constexpr auto first = static_cast<std::size_t>(GameMode::FreeRoam);
        return mode == first ? 0 : mode < first ? mode + 1 : mode;
    }
    // Built-in modes, then the host's mod modes. Works on guests too.
    std::vector<GameModeInfo> list_modes(const CoopNetworkManager& net) const;
    // The mode's display name, including a mod's.
    std::string mode_label(const CoopNetworkManager& net) const;
    // The synced name for any name a player can type, or an empty string.
    std::string resolve_mode(const CoopNetworkManager& net, const std::string& typed) const;
    // The ids the Party Playlist goes through: the competitive modes, then mods' modes with a time
    // limit. One without a limit could hold up the playlist for good.
    std::vector<std::string> playlist_modes() const;

    // Switches to any mode by its synced name, a mod's too. False if there's no such mode.
    bool set_mode_by_id(CoopNetworkManager& net, const std::string& id, EngineAdapter* adapter = nullptr);
    std::vector<GameModeInfo> custom_mode_infos() const;

    // Mod game modes. False if the name is taken, not allowed, or there are too many.
    bool add_custom_mode(CustomMode mode);
    void remove_custom_modes(const std::string& mod_id = "");   // empty = every mod's
    bool custom_round_running(const CoopNetworkManager& net) const;
    // Ends the round after the mod's current call. A player slot wins, or a text such as
    // "HIDERS", or with neither whoever has the top score.
    void request_custom_end(int winner_slot, const std::string& winner_text);
    void add_score(CoopNetworkManager& net, std::uint8_t player, std::int64_t points) { add_player_int(net, player, "score", points); }

    static const std::array<BossRushStage, kBossRushStageCount>& boss_rush_stages();
    static const std::array<PsychicMeritDef, kMeritCount>& merit_catalog();
    static const PsychicMeritDef* find_merit_by_slug(const std::string& slug);
    static bool award_merit(CoopNetworkManager& net,
                            std::uint8_t player_idx,
                            MeritId merit,
                            EngineAdapter* adapter = nullptr);
    static std::int64_t count_player_merits(const CoopNetworkManager& net, std::uint8_t player_idx);
    static bool has_player_merit(const CoopNetworkManager& net, std::uint8_t player_idx, MeritId merit);

    void configure_rules(const GameModeRules& rules);
    const GameModeRules& rules() const { return rules_; }
    // The rules only the host knows. On a guest, what the host last shared, or the normal ones.
    struct HostRules {
        GameModeRules rules;
        std::array<float, kSettingCount> settings = default_settings();
    };
    HostRules host_rules(const CoopNetworkManager& net) const;

    void set_mode(CoopNetworkManager& net, GameMode mode, EngineAdapter* adapter = nullptr);
    void start_hide_and_seek(CoopNetworkManager& net,
                             EngineAdapter* adapter,
                             const std::string& arena_level = "CAMA",
                             float hide_seconds = 20.0f,
                             float round_seconds = 180.0f);
    void start_figment_hunt(CoopNetworkManager& net,
                            EngineAdapter* adapter,
                            const std::string& arena_level = "",
                            float round_seconds = 180.0f,
                            std::int64_t score_goal = 200);
    void start_king_of_the_mind(CoopNetworkManager& net,
                                EngineAdapter* adapter,
                                const std::string& arena_level = "",
                                float round_seconds = 120.0f,
                                std::int64_t score_goal = 150);
    void start_mental_race(CoopNetworkManager& net,
                           EngineAdapter* adapter,
                           const std::string& arena_level = "",
                           float round_seconds = 120.0f);
    void start_boss_rush(CoopNetworkManager& net,
                         EngineAdapter* adapter,
                         int start_stage = 0, bool single_stage = false);
    bool advance_boss_rush_stage(CoopNetworkManager& net,
                                 EngineAdapter* adapter,
                                 bool manual_skip = false);
    void start_psychic_crown(CoopNetworkManager& net,
                             EngineAdapter* adapter,
                             const std::string& arena_level = "",
                             float round_seconds = 120.0f,
                             std::int64_t score_goal = 150);
    void start_floor_is_lava(CoopNetworkManager& net,
                             EngineAdapter* adapter,
                             const std::string& arena_level = "",
                             float round_seconds = 120.0f);
    void start_freeze_tag(CoopNetworkManager& net,
                          EngineAdapter* adapter,
                          const std::string& arena_level = "",
                          float round_seconds = 150.0f);
    void start_hot_potato(CoopNetworkManager& net,
                          EngineAdapter* adapter,
                          const std::string& arena_level = "",
                          float fuse_seconds = 15.0f);
    void start_battle_royale(CoopNetworkManager& net,
                             EngineAdapter* adapter,
                             const std::string& arena_level = "",
                             float round_seconds = 180.0f);
    // Two teams, each with a brain in a jar. Carry the other team's to your own jar.
    void start_capture_brain(CoopNetworkManager& net, EngineAdapter* adapter, const std::string& arena_level = "",
                             float round_seconds = 240.0f);
    // Items on every map around camp. Everyone finds their own, and the first with all of them wins.
    void start_scavenger_hunt(CoopNetworkManager& net, EngineAdapter* adapter);

    struct HuntMap { const char* code; const char* name; };
    static constexpr int kHuntMapCount = 8;
    static constexpr int kHuntItemsPerMap = 2;
    static const std::array<HuntMap, kHuntMapCount>& hunt_map_list();
    // The hunt map a level is, day or night, or -1
    static int hunt_map_of(const std::string& level);
    // Where a map's items are. Empty until someone has been there this round. Works on guests too.
    static std::vector<Vec3> hunt_spots(const CoopNetworkManager& net, int map);
    // Runs on every player's game: the first one on a map tells the host where items can go.
    static void offer_hunt_spots(CoopNetworkManager& net, EngineAdapter& adapter, float seconds_on_map);

    // A race to dust the most cobwebs, in first person
    void start_web_busters(CoopNetworkManager& net, EngineAdapter* adapter, const std::string& arena_level = "",
                           float round_seconds = 180.0f);
    static constexpr std::size_t kWebMapCount = 13;
    static constexpr std::size_t kMaxWebSpots = 30;
    static constexpr float kWebReach = 600.0f;   // how far away a web can be dusted
    static const std::array<const char*, kWebMapCount>& web_maps();
    static bool is_web_map(const std::string& level);
    static bool is_web_trial_map(const std::string& level);
    static constexpr std::size_t kMinWebTrialSpots = 4;
    static bool valid_web_trial_spots(const std::vector<WebSpot>& spots);
    // Where webs can be this round, and a bit for each that has one now. Empty until someone's game has
    // found places. Works on guests too.
    static std::vector<WebSpot> web_spots(const CoopNetworkManager& net);
    static std::uint32_t webs_up(const CoopNetworkManager& net);
    static std::vector<WebSpot> read_web_spots(const std::string& text);
    static std::string web_spots_text(const std::vector<WebSpot>& spots);
    // From each player's own game: places it found, and a web it dusted. The host decides.
    static void offer_web_spots(CoopNetworkManager& net, const std::vector<WebSpot>& spots);
    static void claim_web(CoopNetworkManager& net, int spot);

    static ModePowerLoadout recommended_loadout(GameMode mode, bool is_special_role = false);
    static const char* power_name(PsiPowerId power);
    bool start_ready_check(CoopNetworkManager& net,
                           EngineAdapter* adapter,
                           float duration_seconds = 20.0f);
    bool cancel_ready_check(CoopNetworkManager& net, EngineAdapter* adapter);
    bool is_ready_check_active() const { return readycheck_active_; }
    // One set of silly rules, or two that don't clash. 0 is off, below 0 is the next one.
    void apply_chaos_mutator(CoopNetworkManager& net, EngineAdapter* adapter, int mutator_idx = -1, int second = 0);
    static constexpr int kChaosCount = 8;
    static const char* chaos_name(int mutator_idx);
    static bool chaos_can_stack(int a, int b);
    // After each round, everyone picks the next round's mutator from three.
    void set_chaos_vote(CoopNetworkManager& net, bool on);
    bool chaos_vote_enabled() const { return chaos_vote_; }
    // The open vote's choices with how many picked each. Empty when there's no vote. Works on guests too.
    struct ChaosChoice { std::string name; int votes = 0; };
    // Teams, in modes whose own setting turns them on. 1 is red, 2 is blue, 0 is nobody's.
    static bool teams_on(const CoopNetworkManager& net);
    static int team_of(const CoopNetworkManager& net, std::uint8_t player);
    static bool same_team(const CoopNetworkManager& net, std::uint8_t a, std::uint8_t b);
    static std::int64_t team_score(const CoopNetworkManager& net, int team);
    static const char* team_name(int team) { return team == 1 ? "RED" : team == 2 ? "BLUE" : ""; }
    // The next round of the current mode will be in teams
    bool mode_has_teams(const CoopNetworkManager& net) const;
    // 0 leaves it to the host. It counts from the next round, if the teams stay even.
    static void pick_team(CoopNetworkManager& net, int team);
    static int picked_team(const CoopNetworkManager& net, std::uint8_t player);

    static std::vector<ChaosChoice> chaos_choices(const CoopNetworkManager& net);
    static void pick_chaos_choice(CoopNetworkManager& net, int choice);   // 0 is normal rules
    // Where the best Boss Rush times are kept. None are without it.
    void set_boss_times_file(std::string path) { boss_times_file_ = std::move(path); }
    void set_local_history_file(std::filesystem::path path) { local_history_.configure(std::move(path)); }
    bool local_history_enabled() const { return local_history_.enabled(); }
    // Where the host's /markspot spots are kept. None can be marked without it.
    void set_arena_spots_file(std::string path) { arena_spots_file_ = std::move(path); }
    // Good places on a map for beacons, checkpoints and jars: the ones the host marked if there are at
    // least two, otherwise the ones found around the map's collectibles
    std::vector<Vec3> map_spots(EngineAdapter* adapter, const std::string& level) const;
    GameMode pick_random_party_mode(CoopNetworkManager& net, EngineAdapter* adapter);
    void set_party_playlist(CoopNetworkManager& net, EngineAdapter* adapter, bool enabled, bool with_chaos = false);
    GameMode advance_playlist_mode(CoopNetworkManager& net, EngineAdapter* adapter, bool auto_start = true);
    // How often a mode comes up in the playlist: 0, 1 or 2 times each time around
    int playlist_share(const std::string& id) const {
        return playlist_skipped_.count(id) ? 0 : playlist_doubled_.count(id) ? 2 : 1;
    }
    void set_playlist_share(CoopNetworkManager& net, EngineAdapter* adapter, const std::string& name, int share);
    bool is_party_playlist_enabled() const { return playlist_enabled_; }
    bool is_party_playlist_chaos() const { return playlist_enabled_ && playlist_chaos_; }
    int last_chaos_mutator() const { return last_chaos_mutator_; }
    void reset_session();

    // Starts or restarts a round for the currently active competitive/challenge mode (Host F10 shortcut)
    bool start_active_mode_round(CoopNetworkManager& net, EngineAdapter* adapter);
    // Cleanly cancels an active round back to Waiting without changing modes (Host /stopround)
    bool stop_round(CoopNetworkManager& net, EngineAdapter* adapter);
    // Cycles live across every gameplay mode (Host F11 shortcut)
    GameMode cycle_mode(CoopNetworkManager& net, EngineAdapter* adapter);
    void reset_scores(CoopNetworkManager& net);

    // Processes chat commands like "/char sasha", "/hidestart", "/huntstart", "/kothstart", "/racestart", "/scores"
    // Returns true if the message was handled as a command.
    bool handle_chat_command(CoopNetworkManager& net, EngineAdapter* adapter, const std::string& text);

    // Advances timers, scores, collectible points, objectives, and proximity tags (host-authoritative)
    void tick(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter = nullptr);

    void set_tag_radius(float radius) { tag_radius_ = radius; }
    void set_koth_radius(float radius) { koth_radius_ = radius; }
    void set_race_radius(float radius) { race_radius_ = radius; }
    // Off: the first round always starts with the lowest player slot (for tests).
    void set_random_roles(bool on) { random_roles_ = on; }
    RoundState round_state(const CoopNetworkManager& net) const;
    bool round_in_progress(const CoopNetworkManager& net) const; // Hiding or Active
    GameMode current_mode(const CoopNetworkManager& net) const;
    // Every name and short form players and settings use, such as "koth".
    static std::optional<GameMode> mode_from_name(const std::string& name);

    static std::int64_t collectible_points_for_name(const std::string& entity_name);

private:
    struct ChaosRestorePoint {
        int gravity_pct = 100;
        int speed_pct = 100;
        int scale_pct = 100;
        bool collision = false;
        bool friendly_fire = false;
        bool one_hit_ko = false;
    };
    static float distance_3d(const Vec3& a, const Vec3& b);
    static std::int64_t read_player_int(const CoopNetworkManager& net, std::uint8_t idx, const std::string& key);
    static void add_player_int(CoopNetworkManager& net, std::uint8_t idx, const std::string& key, std::int64_t delta);
    std::uint8_t pick_next_rotated_player(const CoopNetworkManager& net) const;
    std::string find_top_scorer_and_award_win(CoopNetworkManager& net, std::int64_t& out_score) const;
    static std::string build_podium_summary(const CoopNetworkManager& net);
    void rebuild_koth_zones(CoopNetworkManager& net, EngineAdapter* adapter, const std::string& level_code);
    void publish_koth_zone(CoopNetworkManager& net, int zone_idx);

    void tick_coop(CoopNetworkManager& net);
    const CustomMode* active_custom_mode() const;
    bool start_custom_mode(CoopNetworkManager& net, EngineAdapter* adapter, const std::string& arena_level);
    void tick_custom_mode(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    void finish_custom_round(CoopNetworkManager& net, EngineAdapter* adapter);
    void custom_mode_failed(CoopNetworkManager& net, EngineAdapter* adapter);
    void publish_custom_modes(CoopNetworkManager& net);
    void track_players(CoopNetworkManager& net);
    void assign_teams(CoopNetworkManager& net, bool on);
    void tick_teams(CoopNetworkManager& net);
    void publish_team_scores(CoopNetworkManager& net) const;
    bool setting_for_teams(GameMode mode) const;
    // Rules only the host knows, shared so another player can take over.
    void share_rules(CoopNetworkManager& net, float dt_seconds);
    // Reads what share_rules() wrote. False, with `out` only partly filled in, when it's not all there.
    static bool read_host_rules(const CoopNetworkManager& net, HostRules& out, ChaosRestorePoint& base);
    // This player became the host when the last one left: takes on its rules, and plays the round again.
    void take_over(CoopNetworkManager& net, EngineAdapter* adapter);
    void restart_after_takeover(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    void track_round(CoopNetworkManager& net, float dt_seconds);
    void handle_round_changes(CoopNetworkManager& net, RoundState before);
    void remember_wins(const CoopNetworkManager& net);
    std::string build_highlights(const CoopNetworkManager& net) const;
    void tick_hide_and_seek(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    void tick_figment_hunt(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    void tick_king_of_the_mind(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    void tick_mental_race(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    void build_race_course(CoopNetworkManager& net, EngineAdapter* adapter);
    void tick_boss_rush(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    void tick_psychic_crown(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    void tick_floor_is_lava(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    void tick_freeze_tag(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    void tick_hot_potato(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    void tick_battle_royale(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    void tick_capture_brain(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    void tick_scavenger_hunt(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    void tick_web_busters(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    std::string next_web_map(const std::string& here, bool stay);
    void find_web_spots(CoopNetworkManager& net, float dt_seconds, const std::string& arena);
    void use_web_spots(CoopNetworkManager& net, const std::vector<WebSpot>& spots);
    bool put_up_web(const CoopNetworkManager& net, int not_here);
    void take_claimed_webs(CoopNetworkManager& net, float dt_seconds, const std::string& arena);
    void finish_web_busters(CoopNetworkManager& net, EngineAdapter* adapter);
    void clear_webs(CoopNetworkManager& net);
    // What the newer modes' rounds have in common
    void begin_round(CoopNetworkManager& net, GameMode mode, const std::string& level, float seconds, std::int64_t goal);
    void end_round(CoopNetworkManager& net, EngineAdapter* adapter, const std::string& winner, const std::string& chat);
    void run_clock(CoopNetworkManager& net, float dt_seconds);
    // True while a finished round's results are up. Starts the next round after them.
    bool between_rounds(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    // Stops the round when only one player is left
    bool too_few_players(CoopNetworkManager& net, EngineAdapter* adapter);
    void force_friendly_fire(CoopNetworkManager& net, EngineAdapter* adapter);   // until the round is over
    void place_jars(CoopNetworkManager& net, EngineAdapter* adapter, const std::string& level);
    void send_brain_home(CoopNetworkManager& net, int team);
    void publish_brain(CoopNetworkManager& net, int team);
    void clear_brains(CoopNetworkManager& net);
    void clear_hunt(CoopNetworkManager& net);
    void share_sight(CoopNetworkManager& net, float dt_seconds);
    void open_chaos_vote(CoopNetworkManager& net);
    // Applies what won. False when there was no vote or nobody picked.
    bool close_chaos_vote(CoopNetworkManager& net, EngineAdapter* adapter);
    void finish_boss_rush(CoopNetworkManager& net, const std::string& winner, const std::string& chat);
    void track_boss_lives(CoopNetworkManager& net);
    std::vector<int> picked_bosses() const;
    struct BossTime { std::string run; std::int64_t sec = 0; std::string names; };
    std::vector<BossTime> load_boss_times() const;
    // The best times for this run's bosses, fastest first
    std::vector<BossTime> best_boss_times(const std::string& run) const;
    void save_boss_time(CoopNetworkManager& net, std::int64_t sec);
    std::string boss_run_key() const;
    int race_checkpoint_total() const { return kRaceCheckpointCount * static_cast<int>(settings_[RaceLaps]); }
    // Hands the crown over, or drops it where it is with 0xFF
    void give_crown(CoopNetworkManager& net, std::uint8_t player);
    void restore_friendly_fire(CoopNetworkManager& net, EngineAdapter* adapter);
    void clear_chaos_mutator(CoopNetworkManager& net, EngineAdapter* adapter);
    void apply_vote_result(CoopNetworkManager& net, EngineAdapter* adapter,
                           const std::string& kind, const std::string& target);
    void capture_round_roster(CoopNetworkManager& net);
    void enforce_round_roster(CoopNetworkManager& net);
    void answer_merit_requests(CoopNetworkManager& net);
    void share_phase_length(CoopNetworkManager& net);
    void keep_players_on_map(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    void drop_players_who_left_arena(CoopNetworkManager& net, float dt_seconds);
    void replace_missing_seeker(CoopNetworkManager& net, float dt_seconds);
    // Someone in the arena, and someone already caught if there is one.
    std::uint8_t pick_replacement_seeker(const CoopNetworkManager& net) const;
    void gather_in_arena(CoopNetworkManager& net, EngineAdapter* adapter, const std::string& arena, bool wait_for_anchor);
    std::string next_hunt_map(const CoopNetworkManager& net);
    std::string first_hunt_map(const CoopNetworkManager& net);
    void fill_hunt_deck();
    void send_to_start_line(CoopNetworkManager& net, std::uint8_t player, EngineAdapter* adapter);
    static bool has_shared_start(GameMode mode);
    void begin_start_hold(CoopNetworkManager& net);
    bool hold_race_start(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter, const std::string& arena);
    void finish_race(CoopNetworkManager& net, std::uint8_t player);
    void move_stuck_checkpoint(CoopNetworkManager& net, float dt_seconds);
    void scan_lava_height(EngineAdapter* adapter);
    void begin_lava_start(CoopNetworkManager& net, EngineAdapter* adapter);
    bool hold_lava_start(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    void try_lava_start(CoopNetworkManager& net, EngineAdapter* adapter);
    void tick_auto_start(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    int break_seconds(const CoopNetworkManager& net) const;   // 0 when the host starts the next round
    void track_knockouts(const CoopNetworkManager& net);
    void learn_lava_height(const CoopNetworkManager& net, float dt_seconds, const std::string& level);
    // The map, with the rules that change how high players can jump
    static std::string lava_height_key(const CoopNetworkManager& net, const std::string& level);
    float lava_top(const CoopNetworkManager& net, const std::string& level) const;   // where the lava stops rising
    void reset_hits(const CoopNetworkManager& net);
    void track_hits(const CoopNetworkManager& net, float dt_seconds);
    std::uint8_t knockout_credit(const CoopNetworkManager& net, std::uint8_t victim) const;   // 0xFF for nobody
    // The closest eligible player within the radius, or 0xFF. Exact ties go to a
    // different slot each round, so they don't favour the host.
    std::uint8_t nearest_player(const CoopNetworkManager& net, const Vec3& to, float radius,
                                const std::function<bool(std::uint8_t)>& eligible) const;
    void tick_ready_check(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    void tick_lobby_vote(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    void tick_psychic_duel(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter);
    void cancel_active_duel(CoopNetworkManager& net, EngineAdapter* adapter);
    std::vector<std::uint8_t> pick_initial_seekers(const CoopNetworkManager& net, int desired_count, bool first_round);

    GameMode mode_ = GameMode::Coop;
    GameModeRules rules_{};
    std::array<float, kSettingCount> settings_ = default_settings();
    static std::array<float, kSettingCount> default_settings();
    std::vector<CustomMode> custom_modes_;
    bool custom_modes_changed_ = false;
    std::string custom_id_;
    bool custom_end_pending_ = false;
    bool custom_end_failed_ = false;   // the mod's on_end hit an error, so no new round starts by itself
    int custom_winner_slot_ = -1;
    std::string custom_winner_text_;

    // What each player did this round, for the highlights at the end.
    struct RoundStats {
        float role_sec = 0.0f, hold_sec = 0.0f, best_hold_sec = 0.0f;   // hold: without losing it
        float moved = 0.0f;
        float escape = -1.0f;   // the closest the lava came, in units, or below 0
        int steals = 0;
        Vec3 last{};
        bool seen = false;
    };
    std::array<RoundStats, kMaxPlayers> round_stats_{};
    std::int64_t observed_round_ = 0;
    std::array<std::int64_t, kMaxPlayers> wins_before_{};   // to tell who won when the round ends
    bool match_over_ = false;

    // A player who drops out and comes back keeps their wins, and their place in the round.
    struct Remembered {
        std::string name;
        std::int64_t score = 0, wins = 0, tags = 0, round = 0;
        GameMode mode = GameMode::Coop;
        bool in_round = false, out = false, seeker = false;
        int team = 0;
        std::uint32_t seat = 0, join = 0;
    };
    std::array<Remembered, kMaxPlayers> present_{};   // as of the last tick
    std::vector<Remembered> left_;
    std::string active_arena_level_;
    float timer_sec_ = 0.0f;
    float round_duration_sec_ = 180.0f;
    float hide_duration_sec_ = 20.0f;
    float hunt_round_duration_sec_ = 180.0f;
    std::int64_t hunt_score_goal_ = 200;
    float koth_round_duration_sec_ = 120.0f;
    std::int64_t koth_score_goal_ = 150;
    float race_round_duration_sec_ = 120.0f;
    float tag_radius_ = 120.0f;
    float koth_radius_ = 280.0f;
    float race_radius_ = 260.0f;
    float koth_rotate_sec_ = 30.0f;
    float koth_score_accum_ = 0.0f;
    std::int64_t last_published_timer_ = -1;
    std::int64_t last_published_cooldown_ = -1;
    std::int64_t last_published_koth_rotate_ = -1;
    std::int64_t round_number_ = 0;
    std::int64_t total_coop_collected_ = 0;
    std::uint8_t last_seeker_index_ = 0;
    std::uint16_t initial_seeker_mask_ = 0;
    std::uint8_t koth_leader_index_ = 0xFF;
    int koth_zone_index_ = 0;
    bool first_find_awarded_ = false;
    bool last_hider_announced_ = false;
    bool all_ready_announced_ = false;
    int boss_rush_stage_ = 0;   // a place in boss_rush_order_
    std::vector<int> boss_rush_order_;
    std::vector<std::pair<int, float>> boss_rush_splits_;   // boss, seconds
    int boss_rush_lives_ = 0;
    std::array<bool, kMaxPlayers> boss_rush_downed_{};
    std::string boss_times_file_;
    LocalPlayHistory local_history_;
    float local_history_sample_sec_ = 0.0f;
    void track_local_history(const CoopNetworkManager& net, float dt, EngineAdapter* adapter);
    std::string arena_spots_file_;
    std::vector<Vec3> marked_spots(const std::string& level) const;
    bool save_marked_spots(const std::string& level, const std::vector<Vec3>& spots) const;
    void mark_spot(CoopNetworkManager& net, EngineAdapter* adapter, const std::string& what);
    int boss_rush_defeated_ = 0;
    float boss_rush_elapsed_sec_ = 0.0f;
    float boss_rush_stage_elapsed_sec_ = 0.0f;
    float boss_rush_advance_delay_sec_ = 0.0f;
    bool boss_rush_boss_seen_ = false;
    std::int64_t boss_rush_last_hp_ = 100;
    float boss_rush_gone_sec_ = 0.0f;
    bool boss_rush_single_stage_ = false;
    float crown_round_duration_sec_ = 120.0f;
    std::int64_t crown_score_goal_ = 150;
    float crown_radius_ = 155.0f;
    float crown_cooldown_sec_ = 0.0f;
    float crown_score_accum_ = 0.0f;
    float crown_pos_sync_accum_ = 0.0f;
    std::uint8_t crown_holder_idx_ = 0xFF;
    float crown_hold_sec_ = 0.0f;      // how long this player has had it
    std::int64_t crown_value_ = 25;    // what taking it is worth now
    Vec3 crown_pos_{};
    float lava_round_duration_sec_ = 120.0f;
    float lava_base_y_ = 0.0f;
    float lava_y_ = 55.0f;
    // Where a round starts: the lowest place that turned out to be safe to stand on
    struct LavaTry {
        Vec3 at{};
        float drop = 25.0f;   // how far above it to put the player who tries it
    };
    std::vector<LavaTry> lava_tries_;
    std::size_t lava_try_ = 0;
    float lava_try_sec_ = 0.0f;
    float lava_try_y_ = 0.0f;
    float lava_try_still_sec_ = 0.0f;
    bool lava_scouting_ = false;
    Vec3 lava_from_{};
    std::vector<Vec3> lava_low_items_;                // collectibles low on the map, lowest first
    std::map<std::string, Vec3> lava_start_;          // by level
    std::map<std::string, Vec3> lava_low_stood_;      // the lowest place anyone has stood, by level
    std::map<std::string, std::vector<Vec3>> lava_bad_;
    float lava_item_y_ = 0.0f;     // the highest collectible near the arena, or 0 if not known
    bool lava_item_known_ = false;
    std::map<std::string, float> lava_stood_y_;   // the highest place anyone has stood, by lava_height_key
    std::array<float, kMaxPlayers> lava_still_y_{};
    std::array<float, kMaxPlayers> lava_still_sec_{};
    float lava_phase_sec_ = 6.0f;
    bool lava_active_ = false;
    int lava_wave_ = 1;
    std::int64_t last_published_lava_phase_ = -1;
    float freeze_round_duration_sec_ = 150.0f;
    float freeze_rescue_radius_ = 240.0f;
    std::array<float, kMaxPlayers> freeze_grace_sec_{};
    static constexpr float kMinFreezeSec = 1.5f;
    static constexpr float kFreezeHeadStartSec = 8.0f;
    float freeze_head_start_sec_ = 0.0f;   // Taggers wait while Runners spread out
    // By seat_id, so nobody inherits another's time by taking their name. The whole round for those who
    // were there at the start.
    std::unordered_map<std::uint32_t, float> freeze_played_sec_;
    std::array<float, kMaxPlayers> freeze_lock_sec_{};   // until a frozen runner can be thawed
    float potato_base_fuse_sec_ = 15.0f;
    float potato_fuse_sec_ = 15.0f;
    float potato_shield_sec_ = 0.0f;
    float potato_pass_radius_ = 145.0f;
    int potato_wave_ = 1;
    std::uint8_t potato_holder_idx_ = 0xFF;
    std::int64_t last_published_potato_fuse_ = -1;
    bool saved_ff_ = false;            // the host's own PvP setting, while a round changes it
    bool ff_override_active_ = false;
    struct Brain {
        Vec3 jar{}, at{};
        std::uint8_t carrier = 0xFF;
        bool home = true;
        float safe_sec = 0.0f;   // before a guard can take it back
        float lying_sec = 0.0f;  // dropped away from its jar
    };
    std::array<Brain, 3> brains_{};   // by team, 1 and 2
    bool brain_overtime_ = false;           // the next capture wins
    std::uint32_t brain_placed_mask_ = 0;   // who was moved to their own jar
    float brain_round_duration_sec_ = 180.0f;
    std::array<float, kMaxPlayers> br_hit_safe_sec_{};     // one blast can't count twice
    std::int64_t last_hint_second_ = -1;
    float hunt_elapsed_sec_ = 0.0f;
    std::array<float, kHuntMapCount> hunt_wait_{};
    std::array<bool, kHuntMapCount> hunt_revealed_{};
    std::array<float, kMaxPlayers> hunt_hint_distance_{};
    std::array<int, kMaxPlayers> hunt_hint_map_{};

    struct Webs {
        std::vector<WebSpot> spots;
        std::uint32_t up = 0;                              // a bit for each spot with a web
        std::vector<std::pair<float, int>> coming;         // seconds until a new web, and the spot the last one left
        std::array<std::int64_t, kMaxPlayers> seen{};      // each player's claims so far
        std::array<float, kMaxPlayers> wait{};             // before their next one counts
        std::array<float, kMaxPlayers> reached{};          // when they got their latest web
    };
    Webs webs_;
    bool web_waiting_ = false;                             // for places to put webs
    float web_wait_sec_ = 0.0f;
    float web_offer_seen_sec_ = -1.0f;
    float web_elapsed_sec_ = 0.0f;
    float web_round_duration_sec_ = 180.0f;
    std::vector<std::string> web_deck_;                    // maps not played yet
    float sight_wait_sec_ = 0.0f;
    float sight_busy_sec_ = 0.0f;
    std::int64_t sight_id_ = 0;
    float br_round_duration_sec_ = 180.0f;
    float br_drop_duration_sec_ = 30.0f;
    float br_zone_initial_radius_ = 2800.0f;
    float br_zone_min_radius_ = 260.0f;
    float br_zone_radius_ = 2800.0f;
    Vec3 br_zone_center_{};
    float br_storm_tick_accum_ = 0.0f;
    std::array<float, kMaxPlayers> br_storm_damage_accum_{};
    float br_survive_accum_ = 0.0f;
    bool br_shrink_half_announced_ = false;
    bool br_shrink_final_announced_ = false;
    std::array<float, kMaxPlayers> br_prev_hp_{};
    std::array<float, kMaxPlayers> br_storm_exposure_sec_{};
    std::array<std::string, kMaxPlayers> br_hit_by_{};
    std::array<float, kMaxPlayers> br_hit_age_sec_{};
    std::array<float, kMaxPlayers> br_attack_age_sec_{};    // since the host saw this player attack
    std::array<std::uint8_t, kMaxPlayers> br_attacker_{};   // from br_hit_by_, 0xFF when nobody
    std::array<bool, kMaxPlayers> br_downed_{};
    std::array<std::uint32_t, kMaxPlayers> br_down_count_{};
    std::array<float, kMaxPlayers> away_sec_{};
    std::string on_map_arena_;
    std::uint32_t on_map_mask_ = 0;   // who has reached the round's map
    std::array<float, kMaxPlayers> off_map_sec_{};
    float seeker_missing_sec_ = 0.0f;
    float arena_wait_sec_ = 0.0f;      // for the anchor player to load in
    float arena_settle_sec_ = 0.0f;    // then for the map's spots to show up
    float br_load_wait_sec_ = 0.0f;
    std::int64_t br_storm_tick_ = 0;
    std::mt19937 round_rng_{std::random_device{}()};
    bool random_roles_ = true;
    std::vector<GameMode> party_deck_;
    std::vector<std::string> hunt_deck_;   // maps not hunted yet
    Vec3 race_start_{};
    bool race_hold_ = false;        // at the start line
    float race_go_sec_ = -1.0f;     // until GO, or below 0 while players load in
    float race_wait_sec_ = 0.0f;
    std::uint32_t race_lined_mask_ = 0;
    bool race_start_known_ = false; // otherwise it's where the anchor player stands
    std::uint8_t race_first_ = 0xFF;          // the winner, while the others finish
    std::string race_first_name_;
    int race_finished_ = 0;
    std::int64_t race_lead_ = 0;              // the furthest anyone has got
    float race_lead_sec_ = 0.0f;              // and how long ago
    std::array<bool, kRaceCheckpointCount> race_cp_moved_{};
    int race_total_ = kRaceCheckpointCount;   // checkpoints in every lap together
    bool readycheck_active_ = false;
    std::int64_t readycheck_id_ = 0;
    float readycheck_remaining_sec_ = 0.0f;
    std::int64_t last_published_readycheck_sec_ = -1;
    int last_chaos_mutator_ = 0;
    int second_chaos_mutator_ = 0;
    bool chaos_vote_ = false;
    std::int64_t chaos_vote_id_ = 0;
    std::vector<std::pair<int, int>> chaos_vote_options_;   // open while there are any
    // The rules in force before the first Chaos mutator, which /chaos off puts back.
    std::array<std::int64_t, 3> team_left_score_{};   // from players who dropped out this round
    std::uint32_t takeovers_seen_ = 0;
    float share_rules_accum_ = 1.0f;
    float takeover_restart_sec_ = 0.0f;   // above 0 while the others join again
    int takeover_expected_ = 0;
    bool chaos_restore_valid_ = false;
    // A mode or rule vote that passed during a round, applied when the round ends.
    std::string held_vote_kind_;
    std::string held_vote_target_;
    ChaosRestorePoint chaos_restore_{};
    // Players connected when a round of Floor Is Lava, Hot Potato, Battle Royale or Hide & Seek
    // started. Anyone who joins during it sits it out, or joins the Seekers.
    std::uint32_t round_roster_mask_ = 0;
    std::int64_t phase_left_seen_ = -1;   // share_phase_length
    RoundState phase_state_seen_ = RoundState::Waiting;
    GameMode phase_mode_seen_ = GameMode::Coop;
    std::int64_t phase_round_seen_ = 0;
    std::uint32_t late_join_handled_mask_ = 0;
    std::array<std::string, kMaxPlayers> round_roster_names_{};
    bool playlist_enabled_ = false;
    bool playlist_leaves_hangout_ = false;   // turned on in Hangout, so it moves on once 2 players are there
    float auto_start_sec_ = -1.0f;    // until a round starts by itself, or below 0
    bool auto_start_held_ = false;    // the host stopped the last round, or starts each one
    std::array<bool, kMaxPlayers> had_health_{};
    std::array<bool, kMaxPlayers> knocked_down_{};   // dying, or waiting to come back
    bool playlist_chaos_ = false;
    std::size_t playlist_cursor_ = 0;
    std::set<std::string> playlist_skipped_;   // mode ids
    std::set<std::string> playlist_doubled_;   // these come up twice as often
    bool vote_active_ = false;
    std::int64_t vote_id_ = 0;
    std::string vote_kind_;
    std::string vote_target_;
    std::string vote_label_;
    std::uint8_t vote_proposer_ = 0xFF;
    float vote_remaining_sec_ = 0.0f;
    std::int64_t last_published_vote_sec_ = -1;
    std::int64_t local_vote_req_seq_ = 0;
    std::array<std::string, kMaxPlayers> last_seen_vote_req_{};
    std::array<float, kMaxPlayers> vote_propose_cd_sec_{};
    float vote_refused_note_sec_ = 0.0f;
    int duel_state_ = 0; // 0 = none, 1 = pending, 2 = active
    std::int64_t duel_id_ = 0;
    std::uint8_t duel_p1_ = 0xFF;
    std::uint8_t duel_p2_ = 0xFF;
    std::string duel_level_;
    float duel_remaining_sec_ = 0.0f;
    std::int64_t last_published_duel_sec_ = -1;
    bool duel_saved_ff_ = false;
    std::int64_t local_duel_req_seq_ = 0;
    std::array<std::string, kMaxPlayers> last_seen_duel_req_{};
    std::array<float, kMaxPlayers> duel_cd_sec_{};
    RoundState last_observed_round_state_ = RoundState::Waiting;
    std::string pending_arena_reanchor_level_;
    GameMode pending_arena_reanchor_mode_ = GameMode::Coop;
    std::vector<Vec3> koth_zones_;
    std::array<Vec3, kRaceCheckpointCount> race_checkpoints_{};
};

} // namespace psycoop
