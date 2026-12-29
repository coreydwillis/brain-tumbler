#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace psycoop {

constexpr std::size_t kMaxPlayers = 16;

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

// Built-in playable characters (extensible via Character Select mod API)
enum class CharacterId : std::uint16_t {
    Raz = 0,
    Lili = 1,
    Dogen = 2,
    SashaNein = 3,
    MillaVodello = 4,
    FordCruller = 5,
    CoachOleander = 6,
    BoydCooper = 7,
    StraitjacketRaz = 8,
    BobbyZilch = 9,
    Censor = 10,
    Sheegor = 11,
    DrLoboto = 12,
    GMan = 13,
    Gloria = 14,
    FredBonaparte = 15,
    Chloe = 16,
    Benny = 17,
    Maloof = 18,
    Mikhail = 19,
    Phoebe = 20,
    Quentin = 21,
    Vernon = 22,
    Matador = 23,
    Napoleon = 24,
    VelvetopiaRaz = 25,
    NinjaFord = 26,
    ChefFord = 27,
    YoungOleander = 28,
    ElCobra = 29,
    Butcher = 30,
    CasualFred = 31,
    Crystal = 32,
    Elton = 33,
    Nils = 34,
    JT = 35,
    Kitty = 36,
    Franke = 37,
    Clem = 38,
    ScoutmasterFord = 39,
    AdmiralFord = 40,
    ElTiger = 41,
    ElDragon = 42,
    ElEagle = 43,
    Edgar = 44,
    Crispin = 45,
    Becky = 46,
    Jasper = 47,
    Phantom = 48,
    DenMother = 49,
    RainbowSquirt = 50,
    Kochamara = 51,
    KnifeThrower = 52,
    EvilAugustus = 53,
    DemonBunny = 54,
    BurlyCensor = 55,
    BulldogPainter = 56,
    HeartyKnight = 57,
    Milka = 58,
    Chops = 59,
    Elka = 60,
    CampBear = 61,
    CampCougar = 62,
    ElOdio = 63,
    Linda = 64,
    MegaCensor = 65,
    CampSquirrel = 66,
    CampSalamander = 67,
    ColliePainter = 68,
    DalmatianPainter = 69,
    StBernardPainter = 70,
    Lampita = 71,
    BigCensor = 72,
    BombCensor = 73,
    Pokeylope = 74,
    Milkman = 75,
    PigtailDancer = 76,
    AfroDancer = 77,
    ConeDancer = 78,
    TopHatDancer = 79,
    LungfishZealot = 80,
    LungfishOfficer = 81,
    LungfishLady = 82,
    LungfishGent = 83,
    Hellhound = 84,
    Thistle = 85,
    HappyFlower = 86,
    HappyPuppy = 87,
    Harpy = 88,
    HappyBird = 89,
    BucketOfSnails = 90,
    Carpenter = 91,
    PeasantMilitia = 92,
    WaterlooSoldier = 93,
    WalkingCannon = 94,
    Nightmare = 95,
    AsylumRat = 96,
    CircusRabbit = 97,
    Seagull = 98,
    AsylumCrow = 99,
    CustomBase = 1000,
};

// Bitmask of unlocked PSI powers (bits 0..7) and live synced visual/particle FX flags (bits 8..14)
enum PsiPowerFlags : std::uint32_t {
    kPsiNone          = 0,
    kPsiMarksmanship  = 1u << 0,
    kPsiPyrokinesis   = 1u << 1,
    kPsiTelekinesis   = 1u << 2,
    kPsiInvisibility  = 1u << 3,
    kPsiClairvoyance  = 1u << 4,
    kPsiLevitation    = 1u << 5,
    kPsiShield        = 1u << 6,
    kPsiConfusion     = 1u << 7,
    kPsiAll           = 0xFFu,
    // Extended live visual/particle FX bits transmitted in PlayerState::active_psi_power
    kFxBalloonFloat   = 1u << 8,
    kFxDoubleJump     = 1u << 9,
    kFxMeleeSwing     = 1u << 10,
    kFxPalmBomb       = 1u << 11,
    kFxCobwebDuster   = 1u << 12,
    kFxDamaged        = 1u << 13,
    kFxEmoteSparkle   = 1u << 14,
    kFxChargedSlam    = 1u << 15, // the slam was charged, so the game plays its bigger effect
    kFxOnBall         = 1u << 16, // standing on the levitation ball, 100 units above the ground
    kFxDowned         = 1u << 17, // never sent: each game adds it for a teammate it knows is downed
};

// Mirrors sm64coopdx gMarioStates[] - gameplay state for one player
struct PlayerState {
    std::uint8_t local_index = 0; // 0 is always the local player
    Vec3 position{};
    Vec3 velocity{};
    Vec3 rotation_deg{};
    std::uint32_t anim_id = 0;
    float anim_frame = 0.0f;
    std::string anim_name; // Live animation name from GetCurrentAnimName()
    std::uint32_t active_psi_power = kPsiNone;
    std::uint16_t health = 100;
    std::uint16_t max_health = 100;
    CharacterId character = CharacterId::Raz;
    bool in_cutscene = false;
    // Local HUD only. These values are never sent in player snapshots.
    Vec3 radar_camera_forward{}, radar_camera_right{};
};

// Mirrors sm64coopdx gNetworkPlayers[] - connection & world-presence metadata
struct NetworkPlayer {
    bool connected = false;
    std::uint8_t global_index = 0;
    std::string display_name;
    std::string level_code; // e.g., "CASA" (Camp Grounds), "MMI1" (Milkman), "BVES" (Black Velvetopia)
    CharacterId character = CharacterId::Raz;
    bool is_server_host = false;
    bool is_area_host = false; // First player in a given level_code simulates its entities
    std::uint16_t ping_ms = 0;
};

// Shared campaign progression snapshot (mirrors Psychonauts' Lua Saved table)
struct SavedProgression {
    std::uint32_t unlocked_powers = kPsiNone;
    std::uint16_t psi_rank = 1;
    std::uint16_t arrowheads = 0;
    std::uint16_t psi_cards = 0;
    std::uint16_t psi_cores = 0;
    std::uint16_t cobwebs = 0;
    std::uint32_t unlocked_minds_mask = 0;
    std::uint32_t collected_brains_mask = 0;  // 19 camper brains
    std::uint32_t scavenger_items_mask = 0;   // 16 scavenger hunt items
};

// What the group spends: arrowheads, PSI cards, PSI cores and cobwebs. Everyone shares one amount of each.
struct Purse {
    std::array<std::int32_t, 4> count{};
    // The game holds the shared amounts, so a different number means this player found or spent something
    bool placed = false;
};

// Replicated game-world events (puzzles, doors, switches, goals, saved flags, destructibles, shared inventory)
enum class WorldEventKind : std::uint8_t {
    SavedVar       = 1, // Global:save(key, val, scope) / Global:saveGlobal(key, val)
    GoalActivate   = 2, // Global.goalManager:activate(key)
    GoalDeactivate = 3, // Global.goalManager:deactivate(key)
    EntityMessage  = 4, // SendMessage(sender, target, value) for doors/switches/enemies/destructibles
    EntityDestroy  = 5, // KillScript / destructible prop broken in scope (level_code)
    InventoryItem  = 6, // Global.player:addToInventory(item) shared tool/quest item in Co-op
    EnemyDamage    = 7, // Cooperative boss/enemy hit relay in scope (level_code); transient combat event
    TeamHeal       = 8, // Shared Co-op healing pulse in scope (level_code); transient support event
    ReviveAction   = 9, // Co-op rescue news in scope (level_code): "DOWN", "HELP", "HURT", "UP" or "BLEED"; transient
    PowerLanded    = 10, // Where a thrown power went off, "CLOUD" for Confusion, in scope (level_code); transient
};

// Things that happen in a moment. They're for whoever is in the level now, and aren't part of the story.
inline bool is_passing_event(WorldEventKind kind) {
    return kind == WorldEventKind::EnemyDamage || kind == WorldEventKind::TeamHeal || kind == WorldEventKind::ReviveAction ||
           kind == WorldEventKind::PowerLanded;
}

struct WorldEvent {
    WorldEventKind kind = WorldEventKind::SavedVar;
    std::string scope;      // Domain/level code (e.g. "Global", "CA", "MM", "CAMA", "MMI1")
    std::string key;        // Saved var name, Goal name, or Target entity Name
    std::string value;      // Saved scalar value or SendMessage name
    bool is_number = false; // True when SavedVar value should be applied as a Lua number
};

// Area-Host authoritative NPC / enemy transform & animation update
struct NpcSyncEntry {
    std::string entity_name; // Psychonauts script object name (e.g., "Censor1", "Bobby")
    Vec3 position{};
    float yaw = 0.0f;
    std::string anim_name;   // Optional current .jan animation
};

// Active 3D psychic waypoint ping dropped by a player (F5)
struct ActivePing {
    std::uint8_t sender_index = 0;
    std::string sender_name;
    std::string level_code;
    Vec3 position{};
    float remaining_sec = 8.0f;
};

} // namespace psycoop
