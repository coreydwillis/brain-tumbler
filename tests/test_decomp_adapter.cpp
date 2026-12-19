#include "adapter/decomp_engine_adapter.h"

#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <map>
#include <string>
#include <vector>

namespace {

struct MockLua4VM {
    struct Val {
        int type = 0; // 0 = nil, 2 = number, 3 = string
        float num = 0.0f;
        std::string str;
    };

    std::map<std::string, Val> globals;
    std::vector<Val> stack;
    std::vector<std::string> executed_scripts;
    std::vector<std::string> hud_messages;
    bool preload_disabled = false;
    bool cutscene_active = false;
    int helper_chunks_loaded = 0;

    static void* get_state(void* ud) { return ud; }
    static void set_preload(void* ud, bool req) {
        auto* vm = static_cast<MockLua4VM*>(ud);
        if (!req) vm->preload_disabled = true;
    }
    static bool in_cutscene(void* ud) {
        return static_cast<MockLua4VM*>(ud)->cutscene_active;
    }
    static void on_hud(void* ud, const char* msg) {
        static_cast<MockLua4VM*>(ud)->hud_messages.push_back(msg ? msg : "");
    }

    static int lua_dostring(void* L, const char* s) {
        auto* vm = static_cast<MockLua4VM*>(L);
        std::string code = s ? s : "";
        vm->executed_scripts.push_back(code);
        if (code.find("__psycoop_helpers_loaded = 1") != std::string::npos) {
            vm->globals["__psycoop_helpers_loaded"] = Val{2, 1.0f, {}};
        }
        if (code.size() > 2000) {
            ++vm->helper_chunks_loaded;
        }
        if (code == "__psycoop_collected_csv = ''") {
            vm->globals["__psycoop_collected_csv"] = Val{3, 0.0f, ""};
        } else if (code == "__psycoop_world_events_csv = ''") {
            vm->globals["__psycoop_world_events_csv"] = Val{3, 0.0f, ""};
        } else if (code == "__psycoop_npc_states_csv = ''") {
            vm->globals["__psycoop_npc_states_csv"] = Val{3, 0.0f, ""};
        } else if (code.rfind("__psycoop_ensure_puppet(", 0) == 0) {
            vm->globals["__psycoop_puppet_ready"] = Val{2, 1.0f, {}};
        } else if (code.rfind("__psycoop_set_local_char(", 0) == 0) {
            vm->globals["__psycoop_local_char_applied"] = Val{2, 1.0f, {}};
        }
        return 0;
    }

    static void lua_getglobal(void* L, const char* name) {
        auto* vm = static_cast<MockLua4VM*>(L);
        auto it = vm->globals.find(name ? name : "");
        vm->stack.push_back(it != vm->globals.end() ? it->second : Val{});
    }

    static int lua_gettop(void* L) {
        return static_cast<int>(static_cast<MockLua4VM*>(L)->stack.size());
    }

    static void lua_settop(void* L, int idx) {
        auto* vm = static_cast<MockLua4VM*>(L);
        if (idx >= 0 && static_cast<std::size_t>(idx) <= vm->stack.size()) {
            vm->stack.resize(static_cast<std::size_t>(idx));
        }
    }

    static int resolve_idx(const MockLua4VM* vm, int idx) {
        return (idx < 0) ? (static_cast<int>(vm->stack.size()) + idx) : (idx - 1);
    }

    static int lua_type(void* L, int idx) {
        auto* vm = static_cast<MockLua4VM*>(L);
        const int i = resolve_idx(vm, idx);
        if (i < 0 || static_cast<std::size_t>(i) >= vm->stack.size()) return 0;
        return vm->stack[static_cast<std::size_t>(i)].type;
    }

    static float lua_tonumber(void* L, int idx) {
        auto* vm = static_cast<MockLua4VM*>(L);
        const int i = resolve_idx(vm, idx);
        if (i < 0 || static_cast<std::size_t>(i) >= vm->stack.size()) return 0.0f;
        return vm->stack[static_cast<std::size_t>(i)].num;
    }

    static const char* lua_tostring(void* L, int idx) {
        auto* vm = static_cast<MockLua4VM*>(L);
        const int i = resolve_idx(vm, idx);
        if (i < 0 || static_cast<std::size_t>(i) >= vm->stack.size()) return "";
        return vm->stack[static_cast<std::size_t>(i)].str.c_str();
    }
};

} // namespace

int main() {
    using namespace psycoop;

    // 1. Incomplete hook table must safely refuse initialization
    DecompEngineAdapter empty_adapter{};
    assert(!empty_adapter.initialize());
    assert(!empty_adapter.is_lua_ready());

    // 2. Complete hook table initializes and bootstraps all 10 shared Lua 4.0 chunks once
    MockLua4VM vm{};
    DecompEngineHooks hooks{};
    hooks.user_data = &vm;
    hooks.get_global_lua_state = &MockLua4VM::get_state;
    hooks.set_require_preload = &MockLua4VM::set_preload;
    hooks.is_in_cutscene = &MockLua4VM::in_cutscene;
    hooks.on_hud_message = &MockLua4VM::on_hud;
    hooks.lua_dostring = &MockLua4VM::lua_dostring;
    hooks.lua_getglobal = &MockLua4VM::lua_getglobal;
    hooks.lua_gettop = &MockLua4VM::lua_gettop;
    hooks.lua_settop = &MockLua4VM::lua_settop;
    hooks.lua_tonumber = &MockLua4VM::lua_tonumber;
    hooks.lua_tostring = &MockLua4VM::lua_tostring;
    hooks.lua_type = &MockLua4VM::lua_type;

    DecompEngineAdapter adapter(hooks);
    assert(adapter.initialize());
    assert(adapter.is_lua_ready());

    vm.globals["__psycoop_level"] = {3, 0.0f, "CAMA"};
    vm.globals["__psycoop_px"] = {2, 123.5f, {}};
    vm.globals["__psycoop_py"] = {2, 45.0f, {}};
    vm.globals["__psycoop_pz"] = {2, -67.25f, {}};
    vm.globals["__psycoop_ry"] = {2, 90.0f, {}};
    vm.globals["__psycoop_anim"] = {3, 0.0f, "anims/dartnew/run.jan"};
    vm.globals["__psycoop_fx_flags"] = {2, 33.0f, {}};
    vm.globals["__psycoop_hp"] = {2, 4.0f, {}};
    vm.globals["__psycoop_rank"] = {2, 42.0f, {}};
    vm.globals["__psycoop_powers"] = {2, static_cast<float>(kPsiAll), {}};
    vm.globals["__psycoop_collected_csv"] = {3, 0.0f, "Figment1|PsiCard2"};
    vm.cutscene_active = true;

    assert(adapter.get_current_level_code() == "CAMA");
    assert(vm.preload_disabled);
    assert(vm.helper_chunks_loaded == static_cast<int>(sizeof(kSharedLuaHelperChunks) / sizeof(kSharedLuaHelperChunks[0])));

    // Second call must NOT reload helper chunks
    assert(adapter.get_current_level_code() == "CAMA");
    assert(vm.helper_chunks_loaded == static_cast<int>(sizeof(kSharedLuaHelperChunks) / sizeof(kSharedLuaHelperChunks[0])));

    const PlayerState st = adapter.read_local_player_state();
    assert(st.position.x > 123.0f && st.position.x < 124.0f);
    assert(st.anim_name == "anims/dartnew/run.jan");
    assert(st.active_psi_power == 33u);
    assert(st.health == 4u);
    assert(st.in_cutscene);
    assert(adapter.is_in_cutscene());

    const SavedProgression prog = adapter.read_local_saved_progression();
    assert(prog.psi_rank == 42u);
    assert(prog.unlocked_powers == kPsiAll);

    // Collectibles drain + clear
    const auto items = adapter.drain_local_collected_entities();
    assert(items.size() == 2 && items[0] == "Figment1" && items[1] == "PsiCard2");
    assert(adapter.drain_local_collected_entities().empty());

    // Puppet & character operations + HUD callback
    assert(adapter.ensure_remote_puppet(1, CharacterId::Lili));
    assert(adapter.set_local_character(CharacterId::SashaNein));
    adapter.show_hud_message("[psycoopdx] Phase 2 native test");
    assert(vm.hud_messages.size() == 1 && vm.hud_messages[0] == "[psycoopdx] Phase 2 native test");
    adapter.warp_to_level("MMI1");
    assert(adapter.execute_game_lua("Global.player = Global.player"));

    // NaN/Inf teleport coordinates must sanitize cleanly to finite numbers
    adapter.teleport_local_player(Vec3{
        std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::infinity(),
        -std::numeric_limits<float>::infinity()});
    assert(!vm.executed_scripts.empty());
    assert(vm.executed_scripts.back() == "__psycoop_teleport_local(0.000, 0.000, 0.000)");

    // Non-finite / negative VM globals must clamp safely without UB
    vm.globals["__psycoop_hp"] = {2, std::numeric_limits<float>::quiet_NaN(), {}};
    vm.globals["__psycoop_fx_flags"] = {2, -5.0f, {}};
    vm.globals["__psycoop_rank"] = {2, std::numeric_limits<float>::infinity(), {}};
    const PlayerState bad_st = adapter.read_local_player_state();
    assert(bad_st.health == 0u && bad_st.active_psi_power == 0u);
    const SavedProgression bad_prog = adapter.read_local_saved_progression();
    assert(bad_prog.psi_rank == 0u);

    // Replacing hooks with an incomplete table must invalidate readiness immediately
    DecompEngineHooks broken_hooks = hooks;
    broken_hooks.lua_dostring = nullptr;
    adapter.set_hooks(broken_hooks);
    assert(!adapter.is_lua_ready());

    // Restore hooks & re-initialize, then clean shutdown disables lua readiness
    adapter.set_hooks(hooks);
    assert(adapter.initialize() && adapter.is_lua_ready());
    adapter.shutdown();
    assert(!adapter.is_lua_ready());

    std::cout << "All test_decomp_adapter assertions passed!\n";
    return 0;
}
