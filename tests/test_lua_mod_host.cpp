#include "adapter/engine_adapter.h"
#include "mods/gamemode_manager.h"
#include "mods/lua_mod_host.h"
#include "adapter/lua_bridge_script.h"
#include "net/network_manager.h"
#include "ui/ingame_overlay_controller.h"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace psycoop;

class ModMockAdapter final : public EngineAdapter {
public:
    std::string level_code = "CAMA";
    PlayerState local_state{};
    SavedProgression saved_prog{};
    CharacterId local_char = CharacterId::Raz;
    std::vector<std::string> hud_messages;
    std::vector<std::string> sound_cues;
    std::vector<std::string> warps;

    bool initialize() override { return true; }
    void shutdown() override {}
    std::string get_current_level_code() const override { return level_code; }
    PlayerState read_local_player_state() const override { return local_state; }
    SavedProgression read_local_saved_progression() const override { return saved_prog; }
    bool ensure_remote_puppet(std::uint8_t, CharacterId) override { return true; }
    void set_remote_puppet_name(std::uint8_t, const std::string&) override {}
    void update_remote_puppet(std::uint8_t, const PlayerState&) override {}
    void despawn_remote_puppet(std::uint8_t) override {}
    void apply_saved_progression(const SavedProgression& delta) override { saved_prog = delta; }
    void warp_to_level(const std::string& level) override {
        level_code = level;
        warps.push_back(level);
    }
    bool set_local_character(CharacterId character) override { local_char = character; return true; }
    void show_hud_message(const std::string& message) override { hud_messages.push_back(message); }
    void play_sound_cue(const std::string& cue_name) override { sound_cues.push_back(cue_name); }
    bool execute_game_lua(const std::string&) override { return true; }
};

} // namespace

int main() {
    // 1. Strict Sandbox Isolation & Security Guards
    {
        LuaModHost mods;
        mods.initialize();
        assert(mods.is_initialized());

        // Banned stdlibs (io, os, package, debug, dofile, loadfile, load) must all be nil!
        assert(mods.load_mod_string("sandbox_check", R"lua(
            assert(io == nil, "io must be nil")
            assert(os == nil, "os must be nil")
            assert(package == nil, "package must be nil")
            assert(debug == nil, "debug must be nil")
            assert(dofile == nil, "dofile must be nil")
            assert(loadfile == nil, "loadfile must be nil")
            assert(load == nil, "load must be nil")
            assert(collectgarbage == nil, "collectgarbage must be nil")
            assert(string.lower("PSY") == "psy")
            assert(math.floor(3.9) == 3)
        )lua"));

        // Infinite loop must be aborted safely by instruction-budget guard
        assert(!mods.load_mod_string("infinite_loop", "while true do end"));
        assert(mods.last_error().find("instruction budget") != std::string::npos);

        // The limit holds when the mod catches errors, and can't be got around in other ways
        for (const char* loop : {"while true do pcall(function() while true do end end) end",
                                 "while true do xpcall(function() while true do end end, function() while true do end end) end",
                                 "local t = setmetatable({}, {__index = function() while true do end end}) while true do pcall(function() return t.x end) end",
                                 "while true do pcall(string.gsub, 'aaa', 'a', function() while true do end end) end"}) {
            assert(!mods.load_mod_string("caught_loop", loop));
        }
        assert(mods.load_mod_string("no_way_round", R"lua(
            assert(coroutine == nil, "coroutines would each get a limit of their own")
            assert(not pcall(setmetatable, {}, {__gc = function() end}), "__gc runs without a limit")
            assert(getmetatable(setmetatable({}, {__index = {a = 1}})).__index.a == 1)
            assert(getmetatable(setmetatable({}, nil)) == nil)
            local ok, a, b = xpcall(function(x, y) return y, x end, error, 1, 2)
            assert(ok and a == 2 and b == 1)
            local bad, why = xpcall(function(x) error({x}) end, function(e) return e[1] + 1 end, 4)
            assert(bad == false and why == 5)
            local worse, last = xpcall(error, function() error("handler failed", 0) end, "first")
            assert(worse == false and last == "handler failed")
            for _, t in ipairs({gPlayerSyncTable, gGlobalSyncTable, gNetworkPlayers}) do
                assert(not pcall(setmetatable, t, {}) and not getmetatable(t))
            end
            assert(not getmetatable(gPlayerSyncTable[0]) and not getmetatable(gNetworkPlayers[0]))
        )lua"));

        // A mod can't use up the game's memory, and others still load afterwards
        assert(!mods.load_mod_string("memory_hog", "local t = {} for i = 1, 200 do t[i] = string.rep('x', 1048576 + i) end"));
        assert(mods.last_error().find("memory") != std::string::npos);
        assert(mods.load_mod_string("after_hog", "local s = string.rep('x', 1048576) assert(#s == 1048576)"));

        // Precompiled binary Lua bytecode must be rejected ("t" text-only mode)
        std::string fake_bytecode = "\x1bLua\x54\x00";
        assert(!mods.load_mod_string("binary_chunk", fake_bytecode));
    }

    // 2. Live 2-Player Network Sync via gGlobalSyncTable, gPlayerSyncTable, gNetworkPlayers,
    //    HOOK_UPDATE, HOOK_ON_PLAYER_CONNECTED, HOOK_ON_LEVEL_INIT, HOOK_ON_CHAT_MESSAGE,
    //    HOOK_ON_PLAYER_TOUCH, and Custom Slash Commands + TAB Autocomplete
    {
        ModMockAdapter host_ad;
        ModMockAdapter cli_ad;
        host_ad.level_code = "CAMA";
        cli_ad.level_code = "CAMA";
        host_ad.local_state.position = Vec3{0.0f, 0.0f, 0.0f};
        cli_ad.local_state.position = Vec3{50.0f, 0.0f, 0.0f};

        CoopNetworkManager host;
        CoopNetworkManager cli;
        host.set_lan_broadcast_enabled(false);
        assert(host.start_host(0, "ModHost"));
        assert(cli.start_client("127.0.0.1", host.local_port(), "ModClient"));

        auto pump = [&](int steps, float dt = 0.04f) {
            for (int i = 0; i < steps; ++i) {
                host.tick(host_ad, dt);
                cli.tick(cli_ad, dt);
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
        };
        pump(15);
        assert(cli.is_connected());

        LuaModHost host_mods;
        LuaModHost cli_mods;
        host_mods.initialize();
        cli_mods.initialize();

        {   // A mod that keeps running into the limit is turned off, and the others go on
            LuaModHost slow;
            slow.initialize();
            assert(slow.load_mod_string("slow", "-- name: Slow Mod\nhook_event(HOOK_UPDATE, function() slow_runs = (slow_runs or 0) + 1 "
                                                "while true do pcall(function() while true do end end) end end)", &host, &host_ad));
            assert(slow.load_mod_string("fine", "hook_event(HOOK_UPDATE, function() gGlobalSyncTable.slowRuns = slow_runs or 0 end)", &host, &host_ad));
            for (int i = 0; i < 10; ++i) slow.tick(host, host_ad, 0.05f);
            assert(std::get<std::int64_t>(*host.session().global_sync_table().get("slowRuns")) == LuaModHost::kMaxBudgetHits);
            assert(!slow.loaded_mods()[0].loaded && slow.loaded_mods()[1].loaded);
            assert(!host_ad.hud_messages.empty() && host_ad.hud_messages.back().find("Slow Mod was turned off") != std::string::npos);
        }

        // Load custom mod verifying all hooks, sync tables, and slash commands
        assert(host_mods.load_mod_string("test_mod", R"lua(
            -- name: Test Community Mod
            -- description: Verifies sync tables, hooks, and chat commands
            -- version: 1.2.3
            -- requires: Brain Tumbler 2
            -- incompatible: another_mod
            gGlobalSyncTable.modMagic = 42
            gGlobalSyncTable.modTag = "whispering-rock"
            gPlayerSyncTable[0].customScore = 7

            local updates = 0
            local touches = 0
            local last_chat = ""

            hook_event(HOOK_UPDATE, function()
                updates = updates + 1
                gGlobalSyncTable.modUpdates = updates
            end)

            hook_event(HOOK_ON_PLAYER_TOUCH, function(a, b)
                touches = touches + 1
                gGlobalSyncTable.modTouches = touches
            end)

            hook_event(HOOK_ON_CHAT_MESSAGE, function(idx, msg)
                last_chat = tostring(idx) .. ":" .. msg
                gGlobalSyncTable.modLastChat = last_chat
            end)

            hook_chat_command("roll", "Roll psychic dice", function(arg)
                local max_n = tonumber(arg) or 20
                psy_play_sound("PsiCard")
                psy_chat_local("Rolled max=" .. tostring(max_n) .. " players=" .. tostring(network_player_count()))
                return true
            end)
        )lua", &host, &host_ad));

        assert(host_mods.loaded_mods().size() == 1);
        assert(host_mods.loaded_mods()[0].name == "Test Community Mod");
        assert(host_mods.loaded_mods()[0].version == "1.2.3");
        assert(host_mods.loaded_mods()[0].requirements == "Brain Tumbler 2");
        assert(host_mods.loaded_mods()[0].incompatible == "another_mod");
        assert(host_mods.registered_commands().size() == 1);
        assert(host_mods.registered_commands()[0].command == "roll");

        // Tick Host mods & pump network -> verify Host Lua SyncTable writes replicate to Client Lua!
        host_mods.tick(host, host_ad, 0.05f);
        host_mods.tick(host, host_ad, 0.05f);
        pump(10);

        assert(cli_mods.load_mod_string("cli_reader", R"lua(
            assert(not network_is_server(), "client must not be server")
            assert(gGlobalSyncTable.modMagic == 42, "modMagic should replicate")
            assert(gGlobalSyncTable.modTag == "whispering-rock", "modTag should replicate")
            assert(gGlobalSyncTable.modUpdates >= 1, "HOOK_UPDATE should run")
            assert(gGlobalSyncTable.modTouches >= 1, "HOOK_ON_PLAYER_TOUCH should fire")
            assert(gPlayerSyncTable[0].customScore == 7, "gPlayerSyncTable[0] should replicate")
            assert(gNetworkPlayers[0].name == "ModHost", "gNetworkPlayers[0].name")
            assert(gNetworkPlayers[1].name == "ModClient", "gNetworkPlayers[1].name")
        )lua", &cli, &cli_ad));

        // Verify HOOK_ON_CHAT_MESSAGE fires when Client sends chat
        cli.send_chat("hello lua");
        pump(6);
        host_mods.tick(host, host_ad, 0.04f);
        pump(6);
        auto last_chat_val = host.session().global_sync_table().get("modLastChat");
        assert(last_chat_val.has_value() && std::holds_alternative<std::string>(*last_chat_val));
        assert(std::get<std::string>(*last_chat_val) == "1:hello lua");

        // Verify InGameOverlayController TAB autocomplete + dispatch of custom /roll + /mods
        GameModeManager gm;
        InGameOverlayController ov;
        ChatOverlayState chat_st{};
        QuickMenuOverlayState menu_st{};
        auto press_rel = [&](auto fn) {
            OverlayKeySnapshot down{};
            fn(down);
            ov.tick(down, 0.016f, host, gm, host_ad, chat_st, menu_st, &host_mods);
            OverlayKeySnapshot up{};
            ov.tick(up, 0.016f, host, gm, host_ad, chat_st, menu_st, &host_mods);
        };
        auto type_str = [&](const std::string& s) {
            for (char c : s) {
                press_rel([&](OverlayKeySnapshot& k) {
                    if (c >= 'a' && c <= 'z') k.letters[static_cast<std::size_t>(c - 'a')] = true;
                    else if (c >= '0' && c <= '9') k.digits[static_cast<std::size_t>(c - '0')] = true;
                    else if (c == '_') { k.shift = true; k.minus = true; }
                    else if (c == '-') k.minus = true;
                    else if (c == ' ') k.space = true;
                    else if (c == '/') k.slash = true;
                });
            }
        };

        host_ad.hud_messages.clear();
        press_rel([](OverlayKeySnapshot& k) { k.slash = true; });
        type_str("rol");
        press_rel([](OverlayKeySnapshot& k) { k.tab = true; });
        assert(ov.current_input() == "/roll");
        type_str(" 100");
        press_rel([](OverlayKeySnapshot& k) { k.enter = true; });
        bool saw_roll_output = false;
        for (const auto& m : host_ad.hud_messages) {
            if (m.find("Rolled max=100 players=2") != std::string::npos) saw_roll_output = true;
        }
        assert(saw_roll_output);

        // Verify single-match TAB completion advances into command argument completion,
        // and Alt/Option modifier prevents macOS Opt+2/Opt+3 stray digit or shortcut triggers
        press_rel([](OverlayKeySnapshot& k) { k.slash = true; });
        type_str("char");
        press_rel([](OverlayKeySnapshot& k) { k.tab = true; });
        assert(ov.current_input() == "/char ");
        press_rel([](OverlayKeySnapshot& k) { k.tab = true; });
        assert(ov.current_input().rfind("/char ", 0) == 0 && ov.current_input().size() > 6);
        press_rel([](OverlayKeySnapshot& k) { k.escape = true; });
        assert(!ov.is_chat_open());

        // Simulate macOS Opt+3 opening chat while '3' stays held for 1 frame after Option lifts -> NO stray '3'
        {
            OverlayKeySnapshot opt3_down{};
            opt3_down.f3 = true;
            opt3_down.alt = true;
            opt3_down.digits[3] = true;
            ov.tick(opt3_down, 0.016f, host, gm, host_ad, chat_st, menu_st, &host_mods);
            assert(ov.is_chat_open());
            OverlayKeySnapshot opt_lifted{};
            opt_lifted.digits[3] = true; // '3' still physically held -> prev_.digits[3] is true, no rising edge!
            ov.tick(opt_lifted, 0.016f, host, gm, host_ad, chat_st, menu_st, &host_mods);
            assert(ov.current_input().empty());
            press_rel([](OverlayKeySnapshot& k) { k.escape = true; });
        }

        // Verify /mods prints loaded Lua mod & command list
        host_ad.hud_messages.clear();
        press_rel([](OverlayKeySnapshot& k) { k.slash = true; });
        type_str("mods");
        press_rel([](OverlayKeySnapshot& k) { k.enter = true; });
        bool saw_mod_list = false;
        for (const auto& m : host_ad.hud_messages) {
            if (m.find("Test Community Mod") != std::string::npos) saw_mod_list = true;
        }
        assert(saw_mod_list);
        std::string requirements_pages;
        for (int page = 1; page <= 10; ++page) {
            host_ad.hud_messages.clear();
            press_rel([](OverlayKeySnapshot& k) { k.slash = true; });
            type_str("mods test_mod --page " + std::to_string(page));
            press_rel([](OverlayKeySnapshot& k) { k.enter = true; });
            for (const auto& m : host_ad.hud_messages) {
                const auto end = m.find("] ");
                if (end != std::string::npos) requirements_pages += m.substr(end + 2) + " ";
            }
        }
        assert(requirements_pages.find("Requires: Brain Tumbler 2") != std::string::npos);

        // 3. Load all bundled repository example mods from mods/ directory cleanly
        const auto tmp_mods = std::filesystem::temp_directory_path() / "brain_tumbler_test_mods_dir";
        std::error_code ec;
        std::filesystem::remove_all(tmp_mods, ec);
        std::filesystem::create_directories(tmp_mods / "sample-greeter", ec);
        {
            std::ofstream ofs(tmp_mods / "sample-greeter" / "main.lua");
            ofs << "-- name: Sample Greeter\n"
                   "-- description: Temp dir mod\n"
                   "hook_chat_command('hi', 'Say hi', function() psy_chat_local('hi there') return true end)\n";
        }
        LuaModHost dir_mods;
        dir_mods.initialize();
        assert(dir_mods.load_mods_from_directory(tmp_mods, &host, &host_ad) == 1);
        assert(dir_mods.reload_mods(&host, &host_ad) == 1);
        assert(dir_mods.dispatch_chat_command(host, host_ad, "/hi"));
        std::filesystem::remove_all(tmp_mods, ec);

        // Verify new v0.9.41+ Mod API helpers (psy_get_world_name, psy_is_all_powers, psy_teleport, HOOK_ON_ROUND_END)
        assert(host_mods.load_mod_string("round-end-check", R"lua(
            assert(psy_get_world_name("MMI1") == "Milkman Conspiracy", "friendly world name")
            assert(psy_get_world_name(string.rep("A", 128)) == "", "oversized world name capped")
            assert(psy_is_all_powers() == false, "default all powers false")
            assert(psy_teleport(123, 45, 678) == true, "psy_teleport allowed in coop")
            assert(psy_teleport(1e30, 0, 0) == false, "extreme teleport coords rejected")
            hook_event(HOOK_ON_ROUND_END, function(winner)
                gGlobalSyncTable.modLastWinner = winner
            end)
        )lua", &host, &host_ad));
        host.session().global_sync_table().set("winner", std::string("ModHost"));
        host.session().global_sync_table().set("roundState", static_cast<std::int64_t>(3));
        host_mods.tick(host, host_ad, 0.04f);
        {
            auto rw = host.session().global_sync_table().get("modLastWinner");
            assert(rw.has_value() && std::holds_alternative<std::string>(*rw));
            assert(std::get<std::string>(*rw) == "ModHost");
        }

        // Verify failed Lua mods roll back registered hooks & commands (zero leak)
        {
            const std::size_t cmds_before = host_mods.registered_commands().size();
            const std::size_t hooks_before = host_mods.hooks_.size();
            assert(!host_mods.load_mod_string("broken-mod", R"lua(
                hook_event(HOOK_UPDATE, function() end)
                hook_chat_command("ghostcmd", "Should roll back", function() return true end)
                error("intentional init failure")
            )lua", &host, &host_ad));
            assert(host_mods.registered_commands().size() == cmds_before);
            assert(host_mods.hooks_.size() == hooks_before);
            assert(!host_mods.dispatch_chat_command(host, host_ad, "/ghostcmd"));
        }

        // Verify HOOK_ON_CHAT_MESSAGE keeps firing beyond 200 chat messages (monotonic chat seq)
        {
            for (int i = 0; i < 210; ++i) {
                host.send_chat("seq_msg_" + std::to_string(i));
            }
            host_mods.tick(host, host_ad, 0.04f);
            auto last_chat_val = host.session().global_sync_table().get("modLastChat");
            assert(last_chat_val.has_value() && std::holds_alternative<std::string>(*last_chat_val));
            assert(std::get<std::string>(*last_chat_val) == "0:seq_msg_209");
        }

        // Verify Lua 5.4 Mod API v2 (#66) & v0.9.69 Psychic Merits API
        assert(host_mods.load_mod_string("v2-api-host", R"lua(
            assert(psy_character_count() == 100, "100 playable characters")
            assert(psy_gamemode_count() == 15, "15 gamemodes")
            assert(psy_merit_count() == 10, "10 psychic merits")
            assert(psy_get_merit_count(0) == 0, "0 initial merits")
            assert(psy_award_merit(0, "crown_thief") == true, "award crown_thief merit")
            assert(psy_award_merit(0, "crown_thief") == false, "merit award is idempotent")
            assert(psy_get_merit_count(0) == 1, "1 merit unlocked")
            assert(psy_award_merit(0, "not_a_real_merit") == false, "unknown merit rejected")
            assert(psy_get_gravity() == 100 and psy_get_speed() == 100 and psy_get_scale() == 100)
            assert(type(psy_map_spots()) == "table")
            assert(psy_is_one_hit_ko() == false)
            assert(psy_set_gravity(50) == true and psy_get_gravity() == 50)
            assert(psy_set_speed(150) == true and psy_get_speed() == 150)
            assert(psy_set_scale(165) == true and psy_get_scale() == 165)
            assert(psy_set_one_hit_ko(true) == true and psy_is_one_hit_ko() == true)
            assert(psy_start_countdown(4) == true)
            assert(psy_set_gravity(100) == true and psy_set_speed(100) == true)
            assert(psy_set_scale(100) == true and psy_set_one_hit_ko(false) == true)
        )lua", &host, &host_ad));
        assert(host.countdown_seconds_left() >= 3);

        const auto downed_before = cli.session().player_sync_table(cli.local_global_index()).get("isDowned");
        const auto score_before = cli.session().player_sync_table(cli.local_global_index()).get("score");
        // Client mod must be rejected from Host-only v2 modifier setters and authoritative SyncTables
        assert(cli_mods.load_mod_string("v2-api-client", R"lua(
            assert(psy_set_gravity(50) == false, "client cannot set gravity")
            assert(psy_set_speed(150) == false, "client cannot set speed")
            assert(psy_set_scale(165) == false, "client cannot set scale")
            assert(psy_set_one_hit_ko(true) == false, "client cannot set one-hit KO")
            assert(psy_start_countdown(3) == false, "client cannot start countdown")
            gGlobalSyncTable.clientSpoof = "blocked"
            gPlayerSyncTable[0].clientSpoof = "blocked"
            gPlayerSyncTable[network_local_index()].score = 9999
            gPlayerSyncTable[network_local_index()].isDowned = true
            gPlayerSyncTable[network_local_index()].racePlace = 1
            gPlayerSyncTable[network_local_index()].clientSecret = "blocked"
            assert(psy_allow_guest_value("clientNote") == true)
            assert(psy_allow_guest_value("score") == false and psy_allow_guest_value("meritTitle") == false)
            gPlayerSyncTable[network_local_index()].clientNote = "allowed"
        )lua", &cli, &cli_ad));
        assert(!cli.session().global_sync_table().get("clientSpoof").has_value());
        assert(!cli.session().player_sync_table(0).get("clientSpoof").has_value());
        assert(cli.session().player_sync_table(cli.local_global_index()).get("isDowned") == downed_before);
        assert(cli.session().player_sync_table(cli.local_global_index()).get("score") == score_before);
        {
            auto note = cli.session().player_sync_table(cli.local_global_index()).get("clientNote");
            assert(note.has_value() && std::holds_alternative<std::string>(*note) &&
                   std::get<std::string>(*note) == "allowed");
            const auto& mine = cli.session().player_sync_table(cli.local_global_index());
            assert(!mine.get("racePlace").has_value() && !mine.get("clientSecret").has_value());
            // The host keeps it only if its own copy of the mod allows it
            pump(6);
            const auto& there = host.session().player_sync_table(cli.local_global_index());
            assert(!there.get("clientNote").has_value());
            assert(host_mods.load_mod_string("allow-note", "psy_allow_guest_value('clientNote')", &host, &host_ad));
            assert(cli_mods.load_mod_string("note-again", "gPlayerSyncTable[network_local_index()].clientNote = 'again'", &cli, &cli_ad));
            pump(6);
            assert(there.get("clientNote") == std::optional<SyncValue>(std::string("again")));
        }

        // Verify v0.9.67 Mod API v2 float/extreme/NaN clamping & nil countdown default
        assert(host_mods.load_mod_string("v2-api-edge", R"lua(
            assert(psy_set_scale(100 * 1.15) == true and psy_get_scale() == 115)
            assert(psy_set_gravity(1e12) == true and psy_get_gravity() == 200)
            assert(psy_set_scale(0 / 0) == false)
            assert(psy_start_countdown(nil) == true)
            gGlobalSyncTable.nanBlocked = 0 / 0
            assert(psy_set_gravity(100) == true and psy_set_scale(100) == true)
        )lua", &host, &host_ad));
        assert(!host.session().global_sync_table().get("nanBlocked").has_value());

        // Verify failed mod rollback restores overwritten chat command cleanly
        assert(host_mods.load_mod_string("keepme-owner", R"lua(
            hook_chat_command("keepme", "Original handler", function()
                gGlobalSyncTable.keepmeOwner = "original"
                return true
            end)
        )lua", &host, &host_ad));
        assert(!host_mods.load_mod_string("keepme-breaker", R"lua(
            hook_chat_command("keepme", "Broken override", function()
                gGlobalSyncTable.keepmeOwner = "broken"
                return true
            end)
            error("rollback override")
        )lua", &host, &host_ad));
        assert(host_mods.dispatch_chat_command(host, host_ad, "/keepme"));
        {
            auto ko = host.session().global_sync_table().get("keepmeOwner");
            assert(ko.has_value() && std::holds_alternative<std::string>(*ko) &&
                   std::get<std::string>(*ko) == "original");
        }

        // Verify bundled mods/ scripts parse and execute cleanly if repo mods/ is adjacent
        for (const char* rel : {"mods/psychic-greeter/main.lua", "mods/party-announcer/main.lua",
                                "mods/hide-and-seek/main.lua", "mods/red-light-green-light/main.lua",
                                "mods/character-select/main.lua"}) {
            std::filesystem::path candidate = rel;
            if (!std::filesystem::is_regular_file(candidate, ec)) {
                candidate = std::filesystem::path("..") / rel;
            }
            if (std::filesystem::is_regular_file(candidate, ec)) {
                LuaModHost check_host;
                check_host.initialize();
                assert(check_host.load_mod_file(candidate, &host, &host_ad));
                if (std::string(rel).find("party-announcer") != std::string::npos) {
                    assert(check_host.dispatch_chat_command(host, host_ad, "/lowg"));
                    assert(host.gravity_pct() == 50);
                    assert(check_host.dispatch_chat_command(host, host_ad, "/lowg"));
                    assert(host.gravity_pct() == 100);
                    assert(check_host.dispatch_chat_command(host, host_ad, "/bighead"));
                    assert(host.player_scale_pct() == 165);
                    assert(check_host.dispatch_chat_command(host, host_ad, "/bighead"));
                    assert(host.player_scale_pct() == 100);
                    assert(check_host.dispatch_chat_command(host, host_ad, "/hype"));
                }
            }
        }

        // Mods can add game modes. Only the host needs the mod.
        {
            GameModeManager gm;
            GameModeManager guest_gm;
            LuaModHost mods;
            mods.set_gamemode_manager(&gm);
            mods.initialize();
            const auto pump = [&](int n) {
                for (int i = 0; i < n; ++i) {
                    host.tick(host_ad, 0.04f);
                    cli.tick(cli_ad, 0.04f);
                    gm.tick(host, 0.04f, &host_ad);
                    mods.tick(host, host_ad, 0.04f);
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));
                }
            };
            const auto text = [&](CoopNetworkManager& net, const char* key) {
                const auto v = net.session().global_sync_table().get(key);
                return v && std::holds_alternative<std::string>(*v) ? std::get<std::string>(*v) : std::string();
            };
            const auto& guest_score = host.session().player_sync_table(1);
            const auto score_before_round = guest_score.get("score");
            {
                LuaModHost outside_mods;
                outside_mods.set_gamemode_manager(&gm);
                outside_mods.initialize();
                assert(outside_mods.load_mod_string("score_outside_round", R"lua(
                    hook_event(HOOK_UPDATE, function() psy_add_score(1, 5) end)
                )lua", &host, &host_ad));
                outside_mods.tick(host, host_ad, 0.04f);
                assert(guest_score.get("score") == score_before_round);
            }
            const char* kMode = R"lua(
                register_mode({ id = "dash", name = "Dash", description = "Run.", round_time = 60,
                    on_start = function() psy_set_mode_text("GO") psy_set_role(1, "it") end,
                    on_tick = function(dt)
                        psy_add_score(1, 5)
                        gGlobalSyncTable.roundState = 3
                        if gPlayerSyncTable[1].score >= 50 then psy_end_round(1) end
                    end,
                    on_end = function() gGlobalSyncTable.dashEnded = true end })
            )lua";
            assert(mods.load_mod_string("dash_mod", kMode, &host, &host_ad));
            assert(!mods.load_mod_string("dash_copy", kMode, &host, &host_ad));   // same id
            assert(!mods.load_mod_string("bad_id", "register_mode({ id = 'hot_potato', name = 'Tag' })", &host, &host_ad));
            assert(!mods.load_mod_string("half", "register_mode({ id = 'half', name = 'Half' }) error('x')", &host, &host_ad));
            assert(gm.list_modes(host).size() == GameModeManager::kBuiltinModes + 1);   // only dash was kept
            assert(gm.handle_chat_command(host, &host_ad, "/mode dash"));
            assert(gm.current_mode(host) == GameMode::Custom && gm.mode_label(host) == "Dash");
            assert(gm.start_active_mode_round(host, &host_ad));
            assert(text(host, "modeText") == "GO");
            pump(5);
            assert(gm.round_state(host) == RoundState::Active);   // a mod can't write roundState
            assert(guest_gm.mode_label(cli) == "Dash" && guest_gm.list_modes(cli).size() == GameModeManager::kBuiltinModes + 1);
            std::string blocked;
            assert(cli.is_teleport_blocked_by_mode(&blocked) && blocked == "Dash");
            const auto panel = build_mode_hud_panel(cli, guest_gm);
            assert(panel.visible && panel.title.find("DASH") == 0 && panel.role_banner == "YOU'RE IT!");
            pump(10);
            assert(gm.round_state(host) == RoundState::Ended);
            assert(text(host, "winner") == host.session().network_players()[1].display_name);
            assert(host.session().global_sync_table().get("dashEnded").has_value());
            gm.stop_round(host, &host_ad);

            // An error in a mod stops its round and nothing else.
            assert(mods.load_mod_string("broken_mod", R"lua(
                register_mode({ id = "broken", name = "Broken", on_tick = function() error("oops") end })
            )lua", &host, &host_ad));
            assert(gm.handle_chat_command(host, &host_ad, "/mode broken"));
            assert(gm.start_active_mode_round(host, &host_ad));
            pump(2);
            assert(gm.round_state(host) == RoundState::Waiting);

            // An error in on_end keeps the result, tells the lobby, and doesn't start another round.
            assert(mods.load_mod_string("bad_end_mod", R"lua(
                register_mode({ id = "badend", name = "Bad End", round_time = 60,
                    on_tick = function() psy_end_round(1) end, on_end = function() error("oops") end })
            )lua", &host, &host_ad));
            assert(gm.handle_chat_command(host, &host_ad, "/mode badend"));
            assert(gm.start_active_mode_round(host, &host_ad));
            pump(2);
            assert(gm.round_state(host) == RoundState::Ended);
            assert(text(host, "winner") == host.session().network_players()[1].display_name);
            const auto told = std::count_if(host.chat_log().begin(), host.chat_log().end(), [](const auto& line) {
                return line.text.find("next round won't start") != std::string::npos;
            });
            assert(told == 1);
            gm.tick(host, 31.0f, &host_ad);
            assert(gm.round_state(host) == RoundState::Waiting);

            // The samples run a full tick without errors, and removing mods goes back to Free-Roam.
            for (const char* rel : {"mods/red-light-green-light/main.lua"}) {
                std::filesystem::path candidate = std::filesystem::is_regular_file(rel, ec) ? std::filesystem::path(rel)
                                                                                         : std::filesystem::path("..") / rel;
                if (!std::filesystem::is_regular_file(candidate, ec)) continue;
                assert(mods.load_mod_file(candidate, &host, &host_ad));
                assert(gm.handle_chat_command(host, &host_ad, "/mode red_light"));
                assert(gm.start_active_mode_round(host, &host_ad));
                pump(20);
                assert(gm.round_state(host) == RoundState::Active);
            }
            mods.shutdown();
            gm.tick(host, 0.04f, &host_ad);
            assert(gm.current_mode(host) == GameMode::FreeRoam && gm.list_modes(host).size() == GameModeManager::kBuiltinModes);
        }

        cli.stop();
        host.stop();
    }

    std::cout << "All test_lua_mod_host assertions passed!\n";
    return 0;
}
