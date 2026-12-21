#pragma once

// Sandboxed embedded Lua 5.4 Mod API runtime for psycoopdx (Roadmap #3).
// Exposes sm64coopdx-inspired globals (gGlobalSyncTable, gPlayerSyncTable,
// gNetworkPlayers, HOOK_*, hook_event, hook_chat_command, network_is_server,
// psy_chat_local, psy_chat_broadcast, psy_play_sound, psy_warp_level,
// psy_set_character, psy_get_gamemode) with strict sandboxing (no io/os/package/debug)
// and a per-call VM instruction budget guard against infinite loops.

#include "adapter/engine_adapter.h"
#include "net/network_manager.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace psycoop {

enum class LuaHookEvent : int {
    Update = 1,
    OnPlayerConnected = 2,
    OnPlayerDisconnected = 3,
    OnLevelInit = 4,
    OnChatMessage = 5,
    OnPlayerTouch = 6,
    OnRoundEnd = 7,
};

struct LuaModInfo {
    std::string id;
    std::string name;
    std::string description;
    std::string incompatible;
    std::string source_path;
    bool loaded = false;
    std::string error;
};

struct LuaChatCommandInfo {
    std::string command;      // Lowercase command name without leading '/'
    std::string description;
    std::string mod_id;
};

class LuaModHost {
public:
    struct Memory { std::size_t bytes = 0; bool limited = false; };

    static constexpr std::size_t kMaxModFileBytes = 256u * 1024u;
    static constexpr int kInstructionBudgetPerCall = 200000;

    LuaModHost() = default;
    ~LuaModHost();

    LuaModHost(const LuaModHost&) = delete;
    LuaModHost& operator=(const LuaModHost&) = delete;

    void initialize();
    void shutdown();
    bool is_initialized() const { return lua_state_ != nullptr; }

    bool load_mod_string(const std::string& mod_id,
                         const std::string& source,
                         CoopNetworkManager* net = nullptr,
                         EngineAdapter* adapter = nullptr);

    bool load_mod_file(const std::filesystem::path& file_path,
                       CoopNetworkManager* net = nullptr,
                       EngineAdapter* adapter = nullptr);

    // Discovers and loads <mods_dir>/<mod>/main.lua and <mods_dir>/*.lua in sorted order.
    std::size_t load_mods_from_directory(const std::filesystem::path& mods_dir,
                                         CoopNetworkManager* net = nullptr,
                                         EngineAdapter* adapter = nullptr);

    // Tears down and reloads all mods from the last configured mods directory.
    std::size_t reload_mods(CoopNetworkManager* net = nullptr,
                            EngineAdapter* adapter = nullptr);

    // Advances 30 Hz HOOK_UPDATE, player join/leave, level init, chat, and proximity touch hooks.
    void tick(CoopNetworkManager& net, EngineAdapter& adapter, float dt_seconds);

    // Dispatches "/<cmd> [args]" to any Lua mod callback registered via hook_chat_command().
    bool dispatch_chat_command(CoopNetworkManager& net,
                               EngineAdapter& adapter,
                               const std::string& text);

    const std::vector<LuaModInfo>& loaded_mods() const { return mods_; }
    const std::vector<LuaChatCommandInfo>& registered_commands() const { return commands_; }
    const std::string& last_error() const { return last_error_; }
    const std::filesystem::path& mods_directory() const { return mods_dir_; }

    // Internal C-API bridge callbacks (implemented in lua_mod_host.cpp)
    struct HookEntry {
        LuaHookEvent event = LuaHookEvent::Update;
        int lua_ref = -2;
        std::string mod_id;
    };
    struct CommandEntry {
        std::string command;
        std::string description;
        int lua_ref = -2;
        std::string mod_id;
    };
    struct ReplacedCommandBackup {
        std::size_t index = 0;
        CommandEntry entry;
        LuaChatCommandInfo info;
    };

    CoopNetworkManager* active_net_ = nullptr;
    EngineAdapter* active_adapter_ = nullptr;
    std::string loading_mod_id_;
    std::vector<HookEntry> hooks_;
    std::vector<CommandEntry> command_entries_;
    std::vector<LuaChatCommandInfo> commands_;
    std::vector<ReplacedCommandBackup> pending_replaced_cmds_;
    std::string last_error_;

private:
    void fire_event_no_args(LuaHookEvent ev);
    void fire_event_int(LuaHookEvent ev, int arg1);
    void fire_event_two_ints(LuaHookEvent ev, int arg1, int arg2);
    void fire_event_string(LuaHookEvent ev, std::string arg1);
    void fire_event_int_string(LuaHookEvent ev, int arg1, std::string arg2);
    bool invoke_lua_ref(int lua_ref, int nargs, std::string context, bool* out_bool = nullptr);

    static void parse_mod_metadata(const std::string& source, LuaModInfo& info);

    void* lua_state_ = nullptr;
    Memory mod_memory_;
    std::filesystem::path mods_dir_;
    std::vector<LuaModInfo> mods_;

    bool tracking_initialized_ = false;
    std::array<bool, kMaxPlayers> prev_connected_{};
    std::string prev_level_;
    std::int64_t prev_round_state_ = 0;
    std::uint64_t last_chat_seq_seen_ = 0;
    float update_accum_ = 0.0f;
    std::array<std::array<float, kMaxPlayers>, kMaxPlayers> touch_cooldowns_{};
};

} // namespace psycoop
