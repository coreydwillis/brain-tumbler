#include "mods/lua_mod_host.h"

#include "mods/character_registry.h"
#include "mods/gamemode_manager.h"
#include "mods/world_registry.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

namespace psycoop {

namespace {

constexpr const char* kHostRegistryKey = "__psycoop_lua_mod_host";
constexpr const char* kGlobalSyncMt    = "PsyCoop.GlobalSyncTable";
constexpr const char* kPlayerSyncTblMt = "PsyCoop.PlayerSyncTableRoot";
constexpr const char* kPlayerSyncMt    = "PsyCoop.PlayerSyncEntry";
constexpr const char* kNetPlayersMt    = "PsyCoop.NetworkPlayersRoot";
constexpr const char* kNetPlayerMt     = "PsyCoop.NetworkPlayerEntry";

struct PlayerProxyUd {
    int index = 0;
};

struct ScopedRuntimeCtx {
    LuaModHost& host;
    CoopNetworkManager* prev_net = nullptr;
    EngineAdapter* prev_adapter = nullptr;

    ScopedRuntimeCtx(LuaModHost& h, CoopNetworkManager* net, EngineAdapter* adapter)
        : host(h), prev_net(h.active_net_), prev_adapter(h.active_adapter_) {
        host.active_net_ = net;
        host.active_adapter_ = adapter;
    }
    ~ScopedRuntimeCtx() {
        host.active_net_ = prev_net;
        host.active_adapter_ = prev_adapter;
    }
};

LuaModHost* get_host(lua_State* L) {
    lua_getfield(L, LUA_REGISTRYINDEX, kHostRegistryKey);
    auto* host = static_cast<LuaModHost*>(lua_touserdata(L, -1));
    lua_pop(L, 1);
    return host;
}

std::string to_lower_ascii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string sanitize_text(const std::string& raw, std::size_t max_len) {
    std::string out;
    out.reserve(std::min(raw.size(), max_len));
    for (unsigned char c : raw) {
        if (out.size() >= max_len) break;
        if (c == '\r' || c == '\n' || c == '\t') {
            out.push_back(' ');
        } else if (c >= 0x20 && c != 0x7F) {
            out.push_back(static_cast<char>(c));
        }
    }
    return out;
}

bool is_safe_ident(const std::string& s, std::size_t max_len) {
    if (s.empty() || s.size() > max_len) return false;
    for (unsigned char c : s) {
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                        (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

void push_sync_value(lua_State* L, const std::optional<SyncValue>& val) {
    if (!val.has_value() || std::holds_alternative<std::monostate>(*val)) {
        lua_pushnil(L);
    } else if (std::holds_alternative<bool>(*val)) {
        lua_pushboolean(L, std::get<bool>(*val) ? 1 : 0);
    } else if (std::holds_alternative<std::int64_t>(*val)) {
        lua_pushinteger(L, static_cast<lua_Integer>(std::get<std::int64_t>(*val)));
    } else if (std::holds_alternative<double>(*val)) {
        lua_pushnumber(L, static_cast<lua_Number>(std::get<double>(*val)));
    } else if (std::holds_alternative<std::string>(*val)) {
        const auto& s = std::get<std::string>(*val);
        lua_pushlstring(L, s.data(), s.size());
    } else {
        lua_pushnil(L);
    }
}

std::optional<SyncValue> read_sync_value(lua_State* L, int idx) {
    const int t = lua_type(L, idx);
    if (t == LUA_TNIL) {
        return std::monostate{};
    }
    if (t == LUA_TBOOLEAN) {
        return lua_toboolean(L, idx) != 0;
    }
    if (t == LUA_TNUMBER) {
        if (lua_isinteger(L, idx)) {
            return static_cast<std::int64_t>(lua_tointeger(L, idx));
        }
        const double d = static_cast<double>(lua_tonumber(L, idx));
        if (!std::isfinite(d)) {
            return std::nullopt;
        }
        return d;
    }
    if (t == LUA_TSTRING) {
        std::size_t len = 0;
        const char* s = lua_tolstring(L, idx, &len);
        if (!s) return std::string{};
        return sanitize_text(std::string(s, std::min<std::size_t>(len, 256)), 256);
    }
    return std::monostate{};
}

void instruction_limit_hook(lua_State* L, lua_Debug* /*ar*/) {
    luaL_error(L, "mod execution aborted: instruction budget exceeded");
}

// --- Proxy metamethods: gGlobalSyncTable ---

int l_global_sync_index(lua_State* L) {
    auto* host = get_host(L);
    const char* key = luaL_checkstring(L, 2);
    if (!host || !host->active_net_ || !key) {
        lua_pushnil(L);
        return 1;
    }
    push_sync_value(L, host->active_net_->session().global_sync_table().get(key));
    return 1;
}

int l_global_sync_newindex(lua_State* L) {
    auto* host = get_host(L);
    const char* key = luaL_checkstring(L, 2);
    if (!host || !host->active_net_ || !key) {
        return 0;
    }
    // Enforce Host authority: Clients cannot mutate gGlobalSyncTable
    if (host->active_net_->role() != NetworkRole::Host) {
        return 0;
    }
    const std::string k = sanitize_text(key, 64);
    if (k.empty()) return 0;
    if (auto value = read_sync_value(L, 3)) {
        host->active_net_->session().global_sync_table().set(k, *value);
    }
    return 0;
}

// --- Proxy metamethods: gPlayerSyncTable[0..15] ---

int l_player_sync_root_index(lua_State* L) {
    const lua_Integer idx = luaL_checkinteger(L, 2);
    if (idx < 0 || idx >= static_cast<lua_Integer>(kMaxPlayers)) {
        lua_pushnil(L);
        return 1;
    }
    auto* ud = static_cast<PlayerProxyUd*>(lua_newuserdatauv(L, sizeof(PlayerProxyUd), 0));
    ud->index = static_cast<int>(idx);
    luaL_setmetatable(L, kPlayerSyncMt);
    return 1;
}

int l_player_sync_entry_index(lua_State* L) {
    auto* host = get_host(L);
    auto* ud = static_cast<PlayerProxyUd*>(luaL_checkudata(L, 1, kPlayerSyncMt));
    const char* key = luaL_checkstring(L, 2);
    if (!host || !host->active_net_ || !ud || !key) {
        lua_pushnil(L);
        return 1;
    }
    push_sync_value(L, host->active_net_->session().player_sync_table(static_cast<std::uint8_t>(ud->index)).get(key));
    return 1;
}

int l_player_sync_entry_newindex(lua_State* L) {
    auto* host = get_host(L);
    auto* ud = static_cast<PlayerProxyUd*>(luaL_checkudata(L, 1, kPlayerSyncMt));
    const char* key = luaL_checkstring(L, 2);
    if (!host || !host->active_net_ || !ud || !key) {
        return 0;
    }
    const std::string k = sanitize_text(key, 64);
    if (k.empty()) return 0;
    const auto idx = static_cast<std::uint8_t>(ud->index);
    if (host->active_net_->role() != NetworkRole::Host) {
        if (idx != host->active_net_->local_global_index()) {
            return 0;
        }
        if (k == "isSeeker" || k == "isCaught" || k == "score" ||
            k == "wins" || k == "tags" || k == "items" ||
            k == "checkpoint" || k == "streak" || k == "isDowned") {
            return 0;
        }
    }
    if (auto value = read_sync_value(L, 3)) {
        host->active_net_->session().player_sync_table(idx).set(k, *value);
    }
    return 0;
}

// --- Proxy metamethods: gNetworkPlayers[0..15] (read-only) ---

int l_net_players_root_index(lua_State* L) {
    const lua_Integer idx = luaL_checkinteger(L, 2);
    if (idx < 0 || idx >= static_cast<lua_Integer>(kMaxPlayers)) {
        lua_pushnil(L);
        return 1;
    }
    auto* ud = static_cast<PlayerProxyUd*>(lua_newuserdatauv(L, sizeof(PlayerProxyUd), 0));
    ud->index = static_cast<int>(idx);
    luaL_setmetatable(L, kNetPlayerMt);
    return 1;
}

int l_net_player_entry_index(lua_State* L) {
    auto* host = get_host(L);
    auto* ud = static_cast<PlayerProxyUd*>(luaL_checkudata(L, 1, kNetPlayerMt));
    const char* key = luaL_checkstring(L, 2);
    if (!host || !host->active_net_ || !ud || !key) {
        lua_pushnil(L);
        return 1;
    }
    const auto idx = static_cast<std::uint8_t>(ud->index);
    const auto& p = host->active_net_->session().network_players()[idx];
    const auto& st = host->active_net_->latest_player_state(idx);
    const std::string k(key);

    if (k == "connected") {
        lua_pushboolean(L, p.connected ? 1 : 0);
    } else if (k == "name") {
        lua_pushlstring(L, p.display_name.data(), p.display_name.size());
    } else if (k == "level") {
        lua_pushlstring(L, p.level_code.data(), p.level_code.size());
    } else if (k == "character") {
        lua_pushinteger(L, static_cast<lua_Integer>(p.character));
    } else if (k == "characterName") {
        const auto& cdef = CharacterRegistry::find_by_id(p.character);
        lua_pushlstring(L, cdef.short_name.data(), cdef.short_name.size());
    } else if (k == "isServerHost") {
        lua_pushboolean(L, p.is_server_host ? 1 : 0);
    } else if (k == "isAreaHost") {
        lua_pushboolean(L, p.is_area_host ? 1 : 0);
    } else if (k == "pingMs") {
        lua_pushinteger(L, static_cast<lua_Integer>(p.ping_ms));
    } else if (k == "x") {
        lua_pushnumber(L, static_cast<lua_Number>(st.position.x));
    } else if (k == "y") {
        lua_pushnumber(L, static_cast<lua_Number>(st.position.y));
    } else if (k == "z") {
        lua_pushnumber(L, static_cast<lua_Number>(st.position.z));
    } else if (k == "yaw") {
        lua_pushnumber(L, static_cast<lua_Number>(st.rotation_deg.y));
    } else if (k == "hp") {
        lua_pushinteger(L, static_cast<lua_Integer>(st.health));
    } else if (k == "globalIndex") {
        lua_pushinteger(L, static_cast<lua_Integer>(idx));
    } else {
        lua_pushnil(L);
    }
    return 1;
}

// --- Built-in Mod API functions ---

int l_hook_event(lua_State* L) {
    auto* host = get_host(L);
    const lua_Integer ev_id = luaL_checkinteger(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    if (!host) return 0;
    if (ev_id < static_cast<lua_Integer>(LuaHookEvent::Update) ||
        ev_id > static_cast<lua_Integer>(LuaHookEvent::OnRoundEnd)) {
        return luaL_argerror(L, 1, "unknown HOOK_* event id");
    }
    lua_pushvalue(L, 2);
    const int ref = luaL_ref(L, LUA_REGISTRYINDEX);
    host->hooks_.push_back(LuaModHost::HookEntry{
        static_cast<LuaHookEvent>(ev_id), ref, host->loading_mod_id_
    });
    return 0;
}

int l_hook_chat_command(lua_State* L) {
    auto* host = get_host(L);
    const char* raw_cmd = luaL_checkstring(L, 1);
    const char* raw_desc = luaL_optstring(L, 2, "");
    luaL_checktype(L, 3, LUA_TFUNCTION);
    if (!host || !raw_cmd) return 0;

    std::string cmd = to_lower_ascii(raw_cmd);
    if (!cmd.empty() && cmd[0] == '/') cmd.erase(cmd.begin());
    if (!is_safe_ident(cmd, 32)) {
        return luaL_argerror(L, 1, "invalid chat command name");
    }

    lua_pushvalue(L, 3);
    const int ref = luaL_ref(L, LUA_REGISTRYINDEX);
    const std::string desc = sanitize_text(raw_desc ? raw_desc : "", 120);

    // Replace existing entry if same command re-registered
    for (std::size_t i = 0; i < host->command_entries_.size(); ++i) {
        if (host->command_entries_[i].command == cmd) {
            if (!host->loading_mod_id_.empty()) {
                host->pending_replaced_cmds_.push_back(LuaModHost::ReplacedCommandBackup{
                    i, host->command_entries_[i], host->commands_[i]});
            } else if (host->command_entries_[i].lua_ref != LUA_NOREF) {
                luaL_unref(L, LUA_REGISTRYINDEX, host->command_entries_[i].lua_ref);
            }
            host->command_entries_[i].lua_ref = ref;
            host->command_entries_[i].description = desc;
            host->command_entries_[i].mod_id = host->loading_mod_id_;
            host->commands_[i].description = desc;
            host->commands_[i].mod_id = host->loading_mod_id_;
            return 0;
        }
    }
    host->command_entries_.push_back(LuaModHost::CommandEntry{cmd, desc, ref, host->loading_mod_id_});
    host->commands_.push_back(LuaChatCommandInfo{cmd, desc, host->loading_mod_id_});
    return 0;
}

int l_network_is_server(lua_State* L) {
    auto* host = get_host(L);
    const bool is_srv = host && host->active_net_ && host->active_net_->role() == NetworkRole::Host;
    lua_pushboolean(L, is_srv ? 1 : 0);
    return 1;
}

int l_network_local_index(lua_State* L) {
    auto* host = get_host(L);
    const int idx = (host && host->active_net_) ? static_cast<int>(host->active_net_->local_global_index()) : 0;
    lua_pushinteger(L, idx);
    return 1;
}

int l_network_player_count(lua_State* L) {
    auto* host = get_host(L);
    int count = 0;
    if (host && host->active_net_) {
        for (const auto& p : host->active_net_->session().network_players()) {
            if (p.connected) ++count;
        }
    }
    lua_pushinteger(L, count);
    return 1;
}

int l_psy_chat_local(lua_State* L) {
    auto* host = get_host(L);
    const char* raw = luaL_checkstring(L, 1);
    if (host && host->active_adapter_ && raw) {
        const std::string clean = sanitize_text(raw, 200);
        if (!clean.empty()) {
            host->active_adapter_->show_hud_message("[mod] " + clean);
        }
    }
    return 0;
}

int l_psy_chat_broadcast(lua_State* L) {
    auto* host = get_host(L);
    const char* raw = luaL_checkstring(L, 1);
    if (host && host->active_net_ && raw) {
        const std::string clean = sanitize_text(raw, 200);
        if (!clean.empty()) {
            host->active_net_->send_chat(clean);
        }
    }
    return 0;
}

int l_psy_play_sound(lua_State* L) {
    auto* host = get_host(L);
    const char* raw = luaL_checkstring(L, 1);
    if (host && host->active_adapter_ && raw) {
        const std::string cue(raw);
        if (is_safe_ident(cue, 64)) {
            host->active_adapter_->play_sound_cue(cue);
        }
    }
    return 0;
}

int l_psy_warp_level(lua_State* L) {
    auto* host = get_host(L);
    const char* raw = luaL_checkstring(L, 1);
    if (host && host->active_net_ && raw && host->active_net_->role() == NetworkRole::Host) {
        const std::string lvl(raw);
        if (is_safe_ident(lvl, 16)) {
            host->active_net_->broadcast_warp(lvl, host->active_adapter_);
            lua_pushboolean(L, 1);
            return 1;
        }
    }
    lua_pushboolean(L, 0);
    return 1;
}

int l_psy_set_character(lua_State* L) {
    auto* host = get_host(L);
    const char* raw = luaL_checkstring(L, 1);
    if (host && host->active_net_ && raw) {
        if (auto cdef = CharacterRegistry::find_by_short_name(raw)) {
            if (host->active_adapter_) {
                const bool ok = host->active_net_->try_switch_local_character(cdef->id, *host->active_adapter_);
                lua_pushboolean(L, ok ? 1 : 0);
                return 1;
            }
            host->active_net_->set_local_character(cdef->id, nullptr);
            lua_pushboolean(L, 1);
            return 1;
        }
    }
    lua_pushboolean(L, 0);
    return 1;
}

int l_psy_get_gamemode(lua_State* L) {
    auto* host = get_host(L);
    std::string mode = "coop";
    if (host && host->active_net_) {
        auto v = host->active_net_->session().global_sync_table().get("gamemode");
        if (v && std::holds_alternative<std::string>(*v)) {
            mode = std::get<std::string>(*v);
        }
    }
    lua_pushlstring(L, mode.data(), mode.size());
    return 1;
}

int l_psy_get_world_name(lua_State* L) {
    size_t len = 0;
    const char* raw = luaL_checklstring(L, 1, &len);
    if (!raw || len == 0 || len > 64) {
        lua_pushliteral(L, "");
        return 1;
    }
    const std::string name = WorldRegistry::friendly_name(std::string(raw, len));
    lua_pushlstring(L, name.data(), name.size());
    return 1;
}

int l_psy_is_all_powers(lua_State* L) {
    auto* host = get_host(L);
    const bool enabled = (host && host->active_net_ && host->active_net_->unlock_all_powers());
    lua_pushboolean(L, enabled ? 1 : 0);
    return 1;
}

int l_psy_teleport(lua_State* L) {
    auto* host = get_host(L);
    const double x = luaL_checknumber(L, 1);
    const double y = luaL_checknumber(L, 2);
    const double z = luaL_checknumber(L, 3);
    constexpr double kMaxWorldCoord = 500000.0;
    if (!host || !host->active_net_ || !host->active_adapter_ ||
        !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
        std::fabs(x) > kMaxWorldCoord || std::fabs(y) > kMaxWorldCoord || std::fabs(z) > kMaxWorldCoord ||
        host->active_net_->is_teleport_blocked_by_mode()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    host->active_adapter_->teleport_local_player(Vec3{
        static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)
    });
    lua_pushboolean(L, 1);
    return 1;
}

bool read_clamped_int_arg(lua_State* L, int idx, int min_v, int max_v, int& out) {
    const double raw = static_cast<double>(luaL_checknumber(L, idx));
    if (!std::isfinite(raw)) {
        return false;
    }
    const double clamped = std::clamp(std::round(raw),
                                      static_cast<double>(min_v),
                                      static_cast<double>(max_v));
    out = static_cast<int>(clamped);
    return true;
}

int l_psy_get_gravity(lua_State* L) {
    auto* host = get_host(L);
    const int g = (host && host->active_net_) ? host->active_net_->gravity_pct() : 100;
    lua_pushinteger(L, g);
    return 1;
}

int l_psy_set_gravity(lua_State* L) {
    auto* host = get_host(L);
    int pct = 100;
    if (!read_clamped_int_arg(L, 1, 25, 200, pct) ||
        !host || !host->active_net_ || host->active_net_->role() != NetworkRole::Host) {
        lua_pushboolean(L, 0);
        return 1;
    }
    host->active_net_->set_physics_modifiers(pct, host->active_net_->player_speed_pct(), host->active_adapter_);
    lua_pushboolean(L, 1);
    return 1;
}

int l_psy_get_speed(lua_State* L) {
    auto* host = get_host(L);
    const int s = (host && host->active_net_) ? host->active_net_->player_speed_pct() : 100;
    lua_pushinteger(L, s);
    return 1;
}

int l_psy_set_speed(lua_State* L) {
    auto* host = get_host(L);
    int pct = 100;
    if (!read_clamped_int_arg(L, 1, 50, 250, pct) ||
        !host || !host->active_net_ || host->active_net_->role() != NetworkRole::Host) {
        lua_pushboolean(L, 0);
        return 1;
    }
    host->active_net_->set_physics_modifiers(host->active_net_->gravity_pct(), pct, host->active_adapter_);
    lua_pushboolean(L, 1);
    return 1;
}

int l_psy_get_scale(lua_State* L) {
    auto* host = get_host(L);
    const int sc = (host && host->active_net_) ? host->active_net_->player_scale_pct() : 100;
    lua_pushinteger(L, sc);
    return 1;
}

int l_psy_set_scale(lua_State* L) {
    auto* host = get_host(L);
    int pct = 100;
    if (!read_clamped_int_arg(L, 1, 50, 175, pct) ||
        !host || !host->active_net_ || host->active_net_->role() != NetworkRole::Host) {
        lua_pushboolean(L, 0);
        return 1;
    }
    host->active_net_->set_player_scale_pct(pct, host->active_adapter_);
    lua_pushboolean(L, 1);
    return 1;
}

int l_psy_is_one_hit_ko(lua_State* L) {
    auto* host = get_host(L);
    const bool on = (host && host->active_net_ && host->active_net_->one_hit_ko());
    lua_pushboolean(L, on ? 1 : 0);
    return 1;
}

int l_psy_set_one_hit_ko(lua_State* L) {
    auto* host = get_host(L);
    const bool enable = lua_toboolean(L, 1) != 0;
    if (!host || !host->active_net_ || host->active_net_->role() != NetworkRole::Host) {
        lua_pushboolean(L, 0);
        return 1;
    }
    host->active_net_->set_one_hit_ko(enable, host->active_adapter_);
    lua_pushboolean(L, 1);
    return 1;
}

int l_psy_start_countdown(lua_State* L) {
    auto* host = get_host(L);
    int sec = 3;
    if (lua_gettop(L) >= 1 && !lua_isnoneornil(L, 1)) {
        if (!read_clamped_int_arg(L, 1, 1, 10, sec)) {
            lua_pushboolean(L, 0);
            return 1;
        }
    }
    if (!host || !host->active_net_ || host->active_net_->role() != NetworkRole::Host) {
        lua_pushboolean(L, 0);
        return 1;
    }
    host->active_net_->start_countdown(sec, host->active_adapter_);
    lua_pushboolean(L, 1);
    return 1;
}

int l_psy_character_count(lua_State* L) {
    lua_pushinteger(L, static_cast<lua_Integer>(CharacterRegistry::builtins().size()));
    return 1;
}

int l_psy_gamemode_count(lua_State* L) {
    lua_pushinteger(L, 15);
    return 1;
}

int l_psy_merit_count(lua_State* L) {
    lua_pushinteger(L, GameModeManager::kMeritCount);
    return 1;
}

int l_psy_get_merit_count(lua_State* L) {
    auto* host = get_host(L);
    if (!host || !host->active_net_) {
        lua_pushinteger(L, 0);
        return 1;
    }
    int idx = static_cast<int>(host->active_net_->local_global_index());
    if (lua_gettop(L) >= 1 && lua_isinteger(L, 1)) {
        idx = static_cast<int>(lua_tointeger(L, 1));
    }
    if (idx < 0 || idx >= static_cast<int>(kMaxPlayers)) {
        lua_pushinteger(L, 0);
        return 1;
    }
    lua_pushinteger(L, static_cast<lua_Integer>(
                           GameModeManager::count_player_merits(*host->active_net_, static_cast<std::uint8_t>(idx))));
    return 1;
}

int l_psy_award_merit(lua_State* L) {
    auto* host = get_host(L);
    if (!host || !host->active_net_) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const int idx = static_cast<int>(luaL_checkinteger(L, 1));
    const char* slug = luaL_checkstring(L, 2);
    if (idx < 0 || idx >= static_cast<int>(kMaxPlayers) || !slug) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const PsychicMeritDef* def = GameModeManager::find_merit_by_slug(slug);
    if (!def) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const bool awarded = GameModeManager::award_merit(
        *host->active_net_, static_cast<std::uint8_t>(idx), def->id, host->active_adapter_);
    lua_pushboolean(L, awarded ? 1 : 0);
    return 1;
}

int l_sandbox_print(lua_State* L) {
    auto* host = get_host(L);
    if (!host || !host->active_adapter_) return 0;
    const int n = lua_gettop(L);
    std::string line;
    for (int i = 1; i <= n; ++i) {
        if (i > 1) line.push_back(' ');
        size_t len = 0;
        const char* s = luaL_tolstring(L, i, &len);
        if (s) line.append(s, std::min<size_t>(len, 128));
        lua_pop(L, 1);
    }
    const std::string clean = sanitize_text(line, 200);
    if (!clean.empty()) {
        host->active_adapter_->show_hud_message("[mod] " + clean);
    }
    return 0;
}

// Mods share the game's 32-bit address space, so one that builds huge strings or tables gets a
// Lua "not enough memory" error instead of taking the game down. Only mod code is limited: the
// host's own calls into Lua aren't protected, so an error there would end the game.
void* limited_alloc(void* memory, void* ptr, std::size_t old_size, std::size_t new_size) {
    constexpr std::size_t kLimit = 64u * 1024u * 1024u;
    auto& mem = *static_cast<LuaModHost::Memory*>(memory);
    std::size_t& total = mem.bytes;
    const std::size_t before = ptr ? old_size : 0;   // for a new block, old_size is its type
    if (new_size == 0) {
        std::free(ptr);
        total -= before;
        return nullptr;
    }
    if (mem.limited && new_size > before && total - before + new_size > kLimit) return nullptr;
    void* block = std::realloc(ptr, new_size);
    if (block) total = total - before + new_size;
    return block;
}

float dist_3d(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

} // namespace

LuaModHost::~LuaModHost() {
    shutdown();
}

void LuaModHost::initialize() {
    if (lua_state_) {
        return;
    }
    mod_memory_ = {};
    lua_State* L = lua_newstate(limited_alloc, &mod_memory_);
    if (!L) {
        last_error_ = "Failed to allocate Lua 5.4 state";
        return;
    }
    lua_state_ = L;

    // Open ONLY safe standard libraries (strictly NO io, os, package, or debug!)
    luaL_requiref(L, LUA_GNAME, luaopen_base, 1);
    lua_pop(L, 1);
    luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1);
    lua_pop(L, 1);
    luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 1);
    lua_pop(L, 1);
    luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1);
    lua_pop(L, 1);
    luaL_requiref(L, LUA_UTF8LIBNAME, luaopen_utf8, 1);
    lua_pop(L, 1);

    // Strip filesystem / arbitrary-bytecode loaders from base library
    for (const char* banned : {"dofile", "loadfile", "load", "collectgarbage"}) {
        lua_pushnil(L);
        lua_setglobal(L, banned);
    }

    // Store C++ host pointer in Lua registry
    lua_pushlightuserdata(L, this);
    lua_setfield(L, LUA_REGISTRYINDEX, kHostRegistryKey);

    // Register gGlobalSyncTable userdata + metatable
    luaL_newmetatable(L, kGlobalSyncMt);
    lua_pushcfunction(L, l_global_sync_index);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, l_global_sync_newindex);
    lua_setfield(L, -2, "__newindex");
    lua_pop(L, 1);
    lua_newuserdatauv(L, 1, 0);
    luaL_setmetatable(L, kGlobalSyncMt);
    lua_setglobal(L, "gGlobalSyncTable");

    // Register gPlayerSyncTable[0..15]
    luaL_newmetatable(L, kPlayerSyncMt);
    lua_pushcfunction(L, l_player_sync_entry_index);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, l_player_sync_entry_newindex);
    lua_setfield(L, -2, "__newindex");
    lua_pop(L, 1);

    luaL_newmetatable(L, kPlayerSyncTblMt);
    lua_pushcfunction(L, l_player_sync_root_index);
    lua_setfield(L, -2, "__index");
    lua_pop(L, 1);
    lua_newuserdatauv(L, 1, 0);
    luaL_setmetatable(L, kPlayerSyncTblMt);
    lua_setglobal(L, "gPlayerSyncTable");

    // Register gNetworkPlayers[0..15]
    luaL_newmetatable(L, kNetPlayerMt);
    lua_pushcfunction(L, l_net_player_entry_index);
    lua_setfield(L, -2, "__index");
    lua_pop(L, 1);

    luaL_newmetatable(L, kNetPlayersMt);
    lua_pushcfunction(L, l_net_players_root_index);
    lua_setfield(L, -2, "__index");
    lua_pop(L, 1);
    lua_newuserdatauv(L, 1, 0);
    luaL_setmetatable(L, kNetPlayersMt);
    lua_setglobal(L, "gNetworkPlayers");

    // Register HOOK_* constants
    lua_pushinteger(L, static_cast<lua_Integer>(LuaHookEvent::Update));
    lua_setglobal(L, "HOOK_UPDATE");
    lua_pushinteger(L, static_cast<lua_Integer>(LuaHookEvent::OnPlayerConnected));
    lua_setglobal(L, "HOOK_ON_PLAYER_CONNECTED");
    lua_pushinteger(L, static_cast<lua_Integer>(LuaHookEvent::OnPlayerDisconnected));
    lua_setglobal(L, "HOOK_ON_PLAYER_DISCONNECTED");
    lua_pushinteger(L, static_cast<lua_Integer>(LuaHookEvent::OnLevelInit));
    lua_setglobal(L, "HOOK_ON_LEVEL_INIT");
    lua_pushinteger(L, static_cast<lua_Integer>(LuaHookEvent::OnChatMessage));
    lua_setglobal(L, "HOOK_ON_CHAT_MESSAGE");
    lua_pushinteger(L, static_cast<lua_Integer>(LuaHookEvent::OnPlayerTouch));
    lua_setglobal(L, "HOOK_ON_PLAYER_TOUCH");
    lua_pushinteger(L, static_cast<lua_Integer>(LuaHookEvent::OnRoundEnd));
    lua_setglobal(L, "HOOK_ON_ROUND_END");

    // Register Mod API functions
    lua_register(L, "hook_event", l_hook_event);
    lua_register(L, "hook_chat_command", l_hook_chat_command);
    lua_register(L, "network_is_server", l_network_is_server);
    lua_register(L, "network_local_index", l_network_local_index);
    lua_register(L, "network_player_count", l_network_player_count);
    lua_register(L, "psy_chat_local", l_psy_chat_local);
    lua_register(L, "psy_chat_broadcast", l_psy_chat_broadcast);
    lua_register(L, "psy_play_sound", l_psy_play_sound);
    lua_register(L, "psy_warp_level", l_psy_warp_level);
    lua_register(L, "psy_set_character", l_psy_set_character);
    lua_register(L, "psy_get_gamemode", l_psy_get_gamemode);
    lua_register(L, "psy_get_world_name", l_psy_get_world_name);
    lua_register(L, "psy_is_all_powers", l_psy_is_all_powers);
    lua_register(L, "psy_teleport", l_psy_teleport);
    lua_register(L, "psy_get_gravity", l_psy_get_gravity);
    lua_register(L, "psy_set_gravity", l_psy_set_gravity);
    lua_register(L, "psy_get_speed", l_psy_get_speed);
    lua_register(L, "psy_set_speed", l_psy_set_speed);
    lua_register(L, "psy_get_scale", l_psy_get_scale);
    lua_register(L, "psy_set_scale", l_psy_set_scale);
    lua_register(L, "psy_is_one_hit_ko", l_psy_is_one_hit_ko);
    lua_register(L, "psy_set_one_hit_ko", l_psy_set_one_hit_ko);
    lua_register(L, "psy_start_countdown", l_psy_start_countdown);
    lua_register(L, "psy_character_count", l_psy_character_count);
    lua_register(L, "psy_gamemode_count", l_psy_gamemode_count);
    lua_register(L, "psy_merit_count", l_psy_merit_count);
    lua_register(L, "psy_get_merit_count", l_psy_get_merit_count);
    lua_register(L, "psy_award_merit", l_psy_award_merit);
    lua_register(L, "print", l_sandbox_print);
}

void LuaModHost::shutdown() {
    if (lua_state_) {
        lua_close(static_cast<lua_State*>(lua_state_));
        lua_state_ = nullptr;
    }
    hooks_.clear();
    command_entries_.clear();
    commands_.clear();
    mods_.clear();
    tracking_initialized_ = false;
    prev_connected_.fill(false);
    prev_level_.clear();
    prev_round_state_ = 0;
    last_chat_seq_seen_ = 0;
    update_accum_ = 0.0f;
    for (auto& row : touch_cooldowns_) {
        row.fill(0.0f);
    }
}

void LuaModHost::parse_mod_metadata(const std::string& source, LuaModInfo& info) {
    std::istringstream iss(source);
    std::string line;
    int scanned = 0;
    while (std::getline(iss, line) && scanned < 24) {
        ++scanned;
        const auto start = line.find_first_not_of(" \t\r");
        if (start == std::string::npos) continue;
        std::string t = line.substr(start);
        if (t.rfind("--", 0) != 0) break;
        t = t.substr(2);
        const auto kstart = t.find_first_not_of(" \t");
        if (kstart == std::string::npos) continue;
        t = t.substr(kstart);
        const auto colon = t.find(':');
        if (colon == std::string::npos) continue;
        const std::string key = to_lower_ascii(t.substr(0, colon));
        std::string val = t.substr(colon + 1);
        const auto vstart = val.find_first_not_of(" \t");
        if (vstart == std::string::npos) continue;
        val = sanitize_text(val.substr(vstart), 120);
        if (key == "name") info.name = val;
        else if (key == "description") info.description = val;
        else if (key == "incompatible") info.incompatible = val;
    }
}

bool LuaModHost::load_mod_string(const std::string& mod_id,
                                 const std::string& source,
                                 CoopNetworkManager* net,
                                 EngineAdapter* adapter) {
    if (!lua_state_) {
        initialize();
    }
    auto* L = static_cast<lua_State*>(lua_state_);
    if (!L) return false;

    LuaModInfo info{};
    info.id = mod_id;
    info.name = mod_id;
    parse_mod_metadata(source, info);

    if (source.size() > kMaxModFileBytes) {
        info.error = "Mod exceeds maximum 256 KB size limit";
        last_error_ = info.error;
        mods_.push_back(std::move(info));
        return false;
    }

    ScopedRuntimeCtx ctx(*this, net, adapter);
    loading_mod_id_ = mod_id;

    const std::string chunk_name = "@" + mod_id;
    // "t" mode strictly forbids precompiled binary Lua bytecode (security best practice!)
    const int load_rc = luaL_loadbufferx(L, source.data(), source.size(), chunk_name.c_str(), "t");
    if (load_rc != LUA_OK) {
        const char* err = lua_tostring(L, -1);
        info.error = err ? err : "Lua syntax error";
        last_error_ = info.error;
        lua_pop(L, 1);
        loading_mod_id_.clear();
        mods_.push_back(std::move(info));
        return false;
    }

    const std::size_t prev_hooks_size = hooks_.size();
    const std::size_t prev_cmds_size = command_entries_.size();
    pending_replaced_cmds_.clear();

    lua_sethook(L, &instruction_limit_hook, LUA_MASKCOUNT, kInstructionBudgetPerCall);
    mod_memory_.limited = true;
    const int call_rc = lua_pcall(L, 0, 0, 0);
    mod_memory_.limited = false;
    lua_sethook(L, nullptr, 0, 0);
    loading_mod_id_.clear();

    if (call_rc != LUA_OK) {
        const char* err = lua_tostring(L, -1);
        info.error = err ? err : "Lua runtime error";
        last_error_ = info.error;
        lua_pop(L, 1);
        // Roll back any hooks or commands registered before the mod errored/aborted
        while (hooks_.size() > prev_hooks_size) {
            if (hooks_.back().lua_ref != LUA_NOREF) {
                luaL_unref(L, LUA_REGISTRYINDEX, hooks_.back().lua_ref);
            }
            hooks_.pop_back();
        }
        while (command_entries_.size() > prev_cmds_size) {
            if (command_entries_.back().lua_ref != LUA_NOREF) {
                luaL_unref(L, LUA_REGISTRYINDEX, command_entries_.back().lua_ref);
            }
            command_entries_.pop_back();
        }
        if (commands_.size() > prev_cmds_size) {
            commands_.resize(prev_cmds_size);
        }
        for (auto it = pending_replaced_cmds_.rbegin(); it != pending_replaced_cmds_.rend(); ++it) {
            if (it->index < command_entries_.size()) {
                if (command_entries_[it->index].lua_ref != LUA_NOREF) {
                    luaL_unref(L, LUA_REGISTRYINDEX, command_entries_[it->index].lua_ref);
                }
                command_entries_[it->index] = std::move(it->entry);
            }
            if (it->index < commands_.size()) {
                commands_[it->index] = std::move(it->info);
            }
        }
        pending_replaced_cmds_.clear();
        mods_.push_back(std::move(info));
        return false;
    }

    for (const auto& replaced : pending_replaced_cmds_) {
        if (replaced.entry.lua_ref != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, replaced.entry.lua_ref);
        }
    }
    pending_replaced_cmds_.clear();
    info.loaded = true;
    mods_.push_back(std::move(info));
    return true;
}

bool LuaModHost::load_mod_file(const std::filesystem::path& file_path,
                               CoopNetworkManager* net,
                               EngineAdapter* adapter) {
    std::error_code ec;
    if (std::filesystem::is_symlink(file_path, ec) || !std::filesystem::is_regular_file(file_path, ec)) {
        last_error_ = "Skipped non-regular or symlink mod file: " + file_path.string();
        return false;
    }
    const auto sz = std::filesystem::file_size(file_path, ec);
    if (ec || sz > kMaxModFileBytes) {
        last_error_ = "Mod file exceeds 256 KB limit: " + file_path.string();
        return false;
    }
    std::ifstream ifs(file_path, std::ios::binary);
    if (!ifs) {
        last_error_ = "Failed to open mod file: " + file_path.string();
        return false;
    }
    std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    std::string mod_id = file_path.filename() == "main.lua"
                             ? file_path.parent_path().filename().string()
                             : file_path.stem().string();
    if (mod_id.empty()) mod_id = "mod";
    const bool ok = load_mod_string(mod_id, content, net, adapter);
    if (!mods_.empty()) {
        mods_.back().source_path = file_path.string();
    }
    return ok;
}

std::size_t LuaModHost::load_mods_from_directory(const std::filesystem::path& mods_dir,
                                                 CoopNetworkManager* net,
                                                 EngineAdapter* adapter) {
    mods_dir_ = mods_dir;
    std::error_code ec;
    if (mods_dir.empty() || !std::filesystem::is_directory(mods_dir, ec)) {
        return 0;
    }

    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::directory_iterator(mods_dir, ec)) {
        if (ec) break;
        if (entry.is_symlink(ec)) continue;
        if (entry.is_directory(ec)) {
            const auto main_lua = entry.path() / "main.lua";
            if (!std::filesystem::is_symlink(main_lua, ec) && std::filesystem::is_regular_file(main_lua, ec)) {
                files.push_back(main_lua);
            }
        } else if (entry.is_regular_file(ec) && entry.path().extension() == ".lua") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());

    std::size_t loaded_count = 0;
    for (const auto& f : files) {
        if (load_mod_file(f, net, adapter)) {
            ++loaded_count;
        }
    }
    return loaded_count;
}

std::size_t LuaModHost::reload_mods(CoopNetworkManager* net, EngineAdapter* adapter) {
    const std::filesystem::path saved_dir = mods_dir_;
    shutdown();
    initialize();
    if (saved_dir.empty()) {
        return 0;
    }
    return load_mods_from_directory(saved_dir, net, adapter);
}

bool LuaModHost::invoke_lua_ref(int lua_ref, int nargs, std::string context, bool* out_bool) {
    auto* L = static_cast<lua_State*>(lua_state_);
    if (!L || lua_ref == LUA_NOREF) {
        if (L && nargs > 0) lua_pop(L, nargs);
        return false;
    }
    // Push function underneath the nargs already on stack
    lua_rawgeti(L, LUA_REGISTRYINDEX, lua_ref);
    if (nargs > 0) {
        lua_insert(L, -(nargs + 1));
    }
    lua_sethook(L, &instruction_limit_hook, LUA_MASKCOUNT, kInstructionBudgetPerCall);
    const int nresults = out_bool ? 1 : 0;
    mod_memory_.limited = true;
    const int rc = lua_pcall(L, nargs, nresults, 0);
    mod_memory_.limited = false;
    lua_sethook(L, nullptr, 0, 0);

    if (rc != LUA_OK) {
        const char* err = lua_tostring(L, -1);
        last_error_ = "[" + context + "] " + (err ? err : "Lua error");
        lua_pop(L, 1);
        return false;
    }
    if (out_bool) {
        *out_bool = lua_toboolean(L, -1) != 0;
        lua_pop(L, 1);
    }
    return true;
}

void LuaModHost::fire_event_no_args(LuaHookEvent ev) {
    const std::size_t count = hooks_.size();
    for (std::size_t i = 0; i < count && i < hooks_.size(); ++i) {
        if (hooks_[i].event == ev) {
            const int ref = hooks_[i].lua_ref;
            const std::string mod_id = hooks_[i].mod_id;
            invoke_lua_ref(ref, 0, mod_id);
        }
    }
}

void LuaModHost::fire_event_int(LuaHookEvent ev, int arg1) {
    auto* L = static_cast<lua_State*>(lua_state_);
    if (!L) return;
    const std::size_t count = hooks_.size();
    for (std::size_t i = 0; i < count && i < hooks_.size(); ++i) {
        if (hooks_[i].event == ev) {
            const int ref = hooks_[i].lua_ref;
            const std::string mod_id = hooks_[i].mod_id;
            lua_pushinteger(L, arg1);
            invoke_lua_ref(ref, 1, mod_id);
        }
    }
}

void LuaModHost::fire_event_two_ints(LuaHookEvent ev, int arg1, int arg2) {
    auto* L = static_cast<lua_State*>(lua_state_);
    if (!L) return;
    const std::size_t count = hooks_.size();
    for (std::size_t i = 0; i < count && i < hooks_.size(); ++i) {
        if (hooks_[i].event == ev) {
            const int ref = hooks_[i].lua_ref;
            const std::string mod_id = hooks_[i].mod_id;
            lua_pushinteger(L, arg1);
            lua_pushinteger(L, arg2);
            invoke_lua_ref(ref, 2, mod_id);
        }
    }
}

void LuaModHost::fire_event_string(LuaHookEvent ev, std::string arg1) {
    auto* L = static_cast<lua_State*>(lua_state_);
    if (!L) return;
    const std::size_t count = hooks_.size();
    for (std::size_t i = 0; i < count && i < hooks_.size(); ++i) {
        if (hooks_[i].event == ev) {
            const int ref = hooks_[i].lua_ref;
            const std::string mod_id = hooks_[i].mod_id;
            lua_pushlstring(L, arg1.data(), arg1.size());
            invoke_lua_ref(ref, 1, mod_id);
        }
    }
}

void LuaModHost::fire_event_int_string(LuaHookEvent ev, int arg1, std::string arg2) {
    auto* L = static_cast<lua_State*>(lua_state_);
    if (!L) return;
    const std::size_t count = hooks_.size();
    for (std::size_t i = 0; i < count && i < hooks_.size(); ++i) {
        if (hooks_[i].event == ev) {
            const int ref = hooks_[i].lua_ref;
            const std::string mod_id = hooks_[i].mod_id;
            lua_pushinteger(L, arg1);
            lua_pushlstring(L, arg2.data(), arg2.size());
            invoke_lua_ref(ref, 2, mod_id);
        }
    }
}

void LuaModHost::tick(CoopNetworkManager& net, EngineAdapter& adapter, float dt_seconds) {
    if (!net.is_connected()) {
        if (tracking_initialized_) {
            tracking_initialized_ = false;
            prev_connected_.fill(false);
            prev_level_.clear();
            prev_round_state_ = 0;
            last_chat_seq_seen_ = 0;
            update_accum_ = 0.0f;
            for (auto& row : touch_cooldowns_) row.fill(0.0f);
        }
        return;
    }
    if (!lua_state_ || hooks_.empty()) {
        return;
    }

    ScopedRuntimeCtx ctx(*this, &net, &adapter);
    const auto& players = net.session().network_players();
    const auto me_idx = net.local_global_index();

    if (!tracking_initialized_) {
        tracking_initialized_ = true;
        for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
            prev_connected_[i] = players[i].connected;
        }
        prev_level_ = players[me_idx].level_code;
        if (auto rv = net.session().global_sync_table().get("roundState");
            rv && std::holds_alternative<std::int64_t>(*rv)) {
            prev_round_state_ = std::get<std::int64_t>(*rv);
        }
        const auto& chat = net.chat_log();
        last_chat_seq_seen_ = chat.empty() ? 0 : chat.back().seq;
    } else {
        for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
            if (players[i].connected && !prev_connected_[i]) {
                prev_connected_[i] = true;
                fire_event_int(LuaHookEvent::OnPlayerConnected, static_cast<int>(i));
            } else if (!players[i].connected && prev_connected_[i]) {
                prev_connected_[i] = false;
                fire_event_int(LuaHookEvent::OnPlayerDisconnected, static_cast<int>(i));
            }
        }
        const std::string& cur_level = players[me_idx].level_code;
        if (!cur_level.empty() && cur_level != prev_level_) {
            prev_level_ = cur_level;
            fire_event_string(LuaHookEvent::OnLevelInit, cur_level);
        }
        if (auto rv = net.session().global_sync_table().get("roundState");
            rv && std::holds_alternative<std::int64_t>(*rv)) {
            const std::int64_t rs = std::get<std::int64_t>(*rv);
            if (rs == 3 && prev_round_state_ != 3) {
                std::string winner;
                if (auto wv = net.session().global_sync_table().get("winner");
                    wv && std::holds_alternative<std::string>(*wv)) {
                    winner = std::get<std::string>(*wv);
                }
                fire_event_string(LuaHookEvent::OnRoundEnd, winner);
            }
            prev_round_state_ = rs;
        }
        // Snapshot unseen chat entries by value so callbacks mutating chat_log_ cannot UAF or infinite-loop
        std::vector<ChatEntry> pending_chat;
        for (const auto& entry : net.chat_log()) {
            if (entry.seq > last_chat_seq_seen_) {
                pending_chat.push_back(entry);
            }
        }
        for (const auto& entry : pending_chat) {
            last_chat_seq_seen_ = std::max(last_chat_seq_seen_, entry.seq);
            fire_event_int_string(LuaHookEvent::OnChatMessage,
                                  static_cast<int>(entry.sender_global_index),
                                  entry.text);
        }
    }

    const float dt = std::max(0.0f, std::min(dt_seconds, 0.25f));
    for (std::size_t i = 0; i < kMaxPlayers; ++i) {
        for (std::size_t j = 0; j < kMaxPlayers; ++j) {
            if (touch_cooldowns_[i][j] > 0.0f) {
                touch_cooldowns_[i][j] = std::max(0.0f, touch_cooldowns_[i][j] - dt);
            }
        }
    }

    // 30 Hz fixed-rate HOOK_UPDATE + proximity HOOK_ON_PLAYER_TOUCH
    update_accum_ += dt;
    constexpr float kFixedStep = 1.0f / 30.0f;
    int steps = 0;
    while (update_accum_ >= kFixedStep && steps < 4) {
        update_accum_ -= kFixedStep;
        ++steps;
        fire_event_no_args(LuaHookEvent::Update);

        for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
            if (!players[i].connected || players[i].level_code.empty() || !net.has_player_state(i)) continue;
            const PlayerState& si = net.latest_player_state(i);
            for (std::uint8_t j = static_cast<std::uint8_t>(i + 1); j < kMaxPlayers; ++j) {
                if (!players[j].connected || players[j].level_code != players[i].level_code || !net.has_player_state(j)) continue;
                if (touch_cooldowns_[i][j] > 0.0f) continue;
                const PlayerState& sj = net.latest_player_state(j);
                if (dist_3d(si.position, sj.position) <= 120.0f) {
                    touch_cooldowns_[i][j] = 0.5f;
                    fire_event_two_ints(LuaHookEvent::OnPlayerTouch, static_cast<int>(i), static_cast<int>(j));
                    fire_event_two_ints(LuaHookEvent::OnPlayerTouch, static_cast<int>(j), static_cast<int>(i));
                }
            }
        }
    }
}

bool LuaModHost::dispatch_chat_command(CoopNetworkManager& net,
                                       EngineAdapter& adapter,
                                       const std::string& text) {
    if (!lua_state_ || text.empty() || text[0] != '/') {
        return false;
    }
    std::string cmd;
    std::string arg;
    const auto sp = text.find(' ');
    if (sp == std::string::npos) {
        cmd = to_lower_ascii(text.substr(1));
    } else {
        cmd = to_lower_ascii(text.substr(1, sp - 1));
        const auto astart = text.find_first_not_of(" \t", sp + 1);
        if (astart != std::string::npos) {
            arg = text.substr(astart);
        }
    }

    for (std::size_t i = 0; i < command_entries_.size(); ++i) {
        if (command_entries_[i].command == cmd) {
            const int ref = command_entries_[i].lua_ref;
            const std::string mod_id = command_entries_[i].mod_id;
            ScopedRuntimeCtx ctx(*this, &net, &adapter);
            auto* L = static_cast<lua_State*>(lua_state_);
            lua_pushlstring(L, arg.data(), arg.size());
            bool handled = true;
            invoke_lua_ref(ref, 1, mod_id, &handled);
            return handled;
        }
    }
    return false;
}

} // namespace psycoop
