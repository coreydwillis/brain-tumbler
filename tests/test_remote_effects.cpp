// What other players see of a move: it plays once, runs its length, ends, and leaves nothing behind.

#include "adapter/lua_bridge_script.h"

extern "C" {
#include "lauxlib.h"
#include "lualib.h"
}

#include <cstdlib>
#include <iostream>
#include <string>

#define PSY_CHECK(cond)                                                                          \
    do {                                                                                         \
        if (!(cond)) {                                                                           \
            std::cerr << "CHECK FAILED (" << __FILE__ << ":" << __LINE__ << "): " #cond "\n";     \
            std::abort();                                                                        \
        }                                                                                        \
    } while (false)

using namespace psycoop;

namespace {

std::string all_helpers() {
    std::string lua;
    for (const char* chunk : kSharedLuaHelperChunks) lua += chunk;
    return lua;
}

// One function of the script, or nothing if there's none by that name
std::string function(const std::string& lua, const std::string& name) {
    const auto begin = lua.find("function __psycoop_" + name + "(");
    if (begin == std::string::npos) return "";
    const auto end = lua.find("\n    end\n", begin);
    PSY_CHECK(end != std::string::npos);
    return lua.substr(begin, end + 9 - begin);
}

// The parts of the game that effects need: a clock, and effects that are made in pools, stop by themselves
// or don't, and take a moment to fade.
const char* const kGame = R"(
    function floor(x) return x // 1 end
    function strfind(s, what, from, plain) return s:find(what, from, plain and true) end
    strlower, strsub, sin, cos = string.lower, string.sub, math.sin, math.cos
    function LoadAnim(entity, animation) entity.animation = animation return 1 end
    function call(f, args) return pcall(f, table.unpack(args)) end -- Lua 4.0 has this instead of pcall
    local clock, frame_time, runs = 100, 1 / 60, 3
    function GetGameTimeSecs() return clock end

    -- How long each effect sends out particles (none: until it's told to stop), and how long the last ones fade
    local kinds = {PalmBombFX = {0.25, 1.4}, PalmBombSuperFX = {0.25, 1.4}, BVPalmBombFX = {0.25, 1.4},
        PsiBallRingsFX = {nil, 0.4}, PsiShieldFX = {nil, 0.5}, BVPsiShieldFX = {nil, 0.5}, PsiBallRingsBounceFX = {nil, 0.4}, BallPopFX = {0.1, 0.4},
        RailSlideMetalFX = {nil, 0.4}, RailSlideWoodFX = {nil, 0.4},
        RailSlideElectroFX = {nil, 0.4}, RailSlideSACUFX = {nil, 0.4},
        SplashFX = {0.15, 0.5}, BVSplashFX = {0.15, 0.5},
        MeleeCraneFX = {0.2, 1.4}, PsiBlastFX = {0.5, 0.1}, PsiRailFX = {0.4, 0.2}, FireStartFX = {nil, 2.9},
        FireStartExplodeFX = {0.2, 0.5}, ConfusionBombFX = {nil, 2.0}, ConfusionEmitterObject = {nil, 0},
        RazDamageFX = {0.1, 0.4}, RazPreDeathFX = {1.5, 0.5}, RazRespawnFX = {1.2, 0.5}, DusterEndFX = {nil, 0.5},
        invisibilityShockwaveFX = {0.6, 1.0}, LedgeDirtFX = {0.1, 1.4}}
    local all, pools = {}, {}
    seen, waves, errors, dead = {}, {}, 0, {}
    function IsDead(e) return dead[e] and 1 or 0 end
    function KillScript(e) assert(not dead[e], "killed twice") dead[e] = 1 end
    function SetPosition(e, x, y, z) assert(not dead[e]) e.x, e.y, e.z = x, y, z end
    function SetOrientation(e, a, b, c) assert(not dead[e]) e.pitch, e.yaw, e.roll = a, b, c end
    function GetPosition(e) return e.x, e.y, e.z end
    function SetEntityAlpha(e, alpha) assert(not dead[e]) e.alpha = alpha end
    function SetEntityAuraColor(e, r, g, b, a) e.glow, e.r, e.g, e.b = a > 0, r, g, b end
    function __psycoop_set_ent_visible(e, on) e.on = on end
    function __psycoop_make_visual_only() end
    function __psycoop_safe_kill(e) if e and not dead[e] then KillScript(e) end end
    function __psycoop_spawn_fx_prop(name) return {name = name, on = 0} end
    function __psycoop_is_levitate_ball_anim(a) return (a and a:find("ballroll", 1, true)) and 1 or 0 end
    function __psycoop_anim_seq_tag(a) return (a or ""):match("#.*") or "" end

    local function make(class)
        local name = class:match("[^.]*$")
        local kind = kinds[name]
        assert(kind, "the game has no " .. class)
        local fx = {class = name, bDone = 1, pooled = false}
        function fx:run()
            assert(not self.pooled and not dead[self])
            if name == "PsiRailFX" then assert(self.ownerBlast, "attempt to index field `ownerBlast'") end
            self.bDone, self.sending = 0, true
            self.ends = kind[1] and clock + kind[1]
            seen[name] = seen[name] or {count = 0, time = 0}
            seen[name].count = seen[name].count + 1
            seen[name].last = self
        end
        function fx:stop()
            assert(not self.pooled and not dead[self])
            if name == "ConfusionEmitterObject" then error("attempt to index field `confusionFX'") end
            if self.sending then self.sending, self.ends, self.gone = false, nil, clock + kind[2] end
        end
        function fx:killSelf() -- wipes what's in the air
            assert(not self.pooled and not dead[self], "given back twice")
            self.pooled, self.sending, self.ends, self.gone, self.bDone = true, false, nil, nil, 1
            pools[class].free[#pools[class].free + 1] = self
        end
        all[#all + 1] = fx
        return fx
    end
    Global = {player = {x = 0, y = 0, z = 0}, levelScript = {ledgeDirtEmitterName = "Global.Effects.LedgeDirtFX"}}
    function Global.levelScript:getPool(class)
        pools[class] = pools[class] or {free = {}, get = function(self)
            local fx = table.remove(self.free) or make(class)
            fx.pooled = false
            return fx
        end}
        return pools[class]
    end
    function SpawnScript(class, name)
        assert(class == "Global.Props.DartShockwave", "not from a pool: " .. class)
        local wave = {name = name, explode = function(self) waves[#waves + 1] = self end}
        return wave
    end

    function playing()
        local list = {}
        for _, fx in ipairs(all) do
            if not fx.pooled and not dead[fx] and fx.bDone == 0 then list[#list + 1] = fx.class end
        end
        return list
    end

    -- One frame of the game. players is {key = {animation, flags}}, and the script runs a few times a frame.
    local actors = {}
    function frame(players)
        for i = 1, runs do
            __psycoop_level_age = (__psycoop_level_age or 0) + 1
            if not pcall(__psycoop_reap_fx, 0) then errors = errors + 1 end
        end
        for key, move in pairs(players) do
            actors[key] = actors[key] or {}
            local ok, why = pcall(__psycoop_sync_actor_fx, key, actors[key], move[3] or 0, move[4] or 0, move[5] or 0, 0, 0, 0, move[1], 0, move[2] or 0)
            if not ok then errors = errors + 1 print(why) end
        end
        clock = clock + frame_time
        for _, fx in ipairs(all) do
            if fx.ends and clock >= fx.ends then fx.sending, fx.ends, fx.gone = false, nil, clock + kinds[fx.class][2] end
            if fx.gone and clock >= fx.gone then fx.gone, fx.bDone = nil, 1 end
            if not fx.pooled and fx.bDone == 0 and seen[fx.class] then seen[fx.class].time = seen[fx.class].time + frame_time end
        end
    end
    function play(players, seconds)
        for i = 1, math.ceil(seconds / frame_time) do frame(players) end
    end
    function speed(fps, times) frame_time, runs = 1 / fps, times end
    function fresh() seen, waves = {}, {} end
    function count(name) return seen[name] and seen[name].count or 0 end
    actor_of = function(key) return actors[key] end
)";

void run(const std::string& script) {
    const std::string lua = all_helpers();
    std::string code = kGame;
    // What the script keeps, by both the present names and the older ones
    for (const char* table : {"fx_live", "fx_moves", "fx_clock", "fx_shock", "fx_endless", "fx_velvet", "fx_pool",
                              "fx_p_cd", "fx_slam", "fx_djump", "fx_exp", "fx_fist", "fx_fist_ticks", "fx_fist_seq",
                              "fx_bubble", "fx_bubble_ticks", "fx_bubble_mode", "fx_bubble_yoff", "fx_beam", "fx_beam_ticks",
                              "fx_beam_seq", "fx_invis", "fx_invis_actor", "fx_aura_ticks", "fx_duster", "fx_duster_ticks"})
        code += std::string("__psycoop_") + table + " = {}\n";
    code += "__psycoop_fx_ring = 0\n";
    for (const char* list : {"__psycoop_fx_endless['", "__psycoop_fx_velvet['"}) {
        for (auto at = lua.find(list); at != std::string::npos; at = lua.find(list, at + 1))
            code += lua.substr(at, lua.find('\n', at) + 1 - at);
    }
    for (const char* name : {"has_bit", "in_velvet", "fx_now", "fx_step", "fx_starts", "fx_ready", "stop_fx", "stop_fx_slot",
                             "reap_fx", "clear_fx", "free_fx_slot", "burst_fx", "hold_fx", "shockwave", "show_revived",
                             "share_cloud", "find_grenade_cb", "watch_own_throw", "show_cloud",
                             "clear_invisibility", "set_invisibility", "cleanup_actor_fx", "rail_fx", "sync_rail_fx", "sync_actor_particles", "sync_actor_fx", "show_ping", "set_puppet_seeker", "role_prefix",
                             "tick_mode_aura", "clear_role_marker", "tick_role_marker", "set_local_hunt_seeker", "tick_local_hunt_seeker_marker", "local_emote_fx", "remote_emote_fx"})
        code += function(lua, name) + "\n";

    lua_State* L = luaL_newstate();
    luaL_requiref(L, "_G", luaopen_base, 1);
    luaL_requiref(L, "string", luaopen_string, 1);
    luaL_requiref(L, "table", luaopen_table, 1);
    luaL_requiref(L, "math", luaopen_math, 1);
    lua_pop(L, 4);
    const bool ok = luaL_dostring(L, code.c_str()) == LUA_OK && luaL_dostring(L, script.c_str()) == LUA_OK;
    if (!ok) std::cerr << lua_tostring(L, -1) << "\n";
    PSY_CHECK(ok);
    lua_close(L);
}

// Each move plays its effects once and at full length, whatever the frame rate, and then nothing is left
void test_each_move() {
    run(R"(
        local dir = "anims/dartnew/"
        local moves = {
            {"slam", "PalmBomb_end.jan", 2048, 0.5, {PalmBombFX = 1.6}, 1},
            {"slam from the ball", "bubblebomb_end.jan", 512 + 65536, 0.5, {PalmBombFX = 1.6}, 1},
            {"charged slam", "PalmBomb_end.jan", 2048 + 32768, 0.5, {PalmBombSuperFX = 1.6}, 0},
            {"double jump", "doublejump.jan", 512, 0.4, {PsiBallRingsBounceFX = 0.4, BallPopFX = 0.4}, 0},
            {"water hop", "hop_water.jan", 0, 0.4, {SplashFX = 0.5}, 0},
            {"third hit", "Melee/Crane.jan", 1024, 0.4, {MeleeCraneFX = 1.5}, 0},
            {"PSI Blast", "psiblast_headbutt.jan", 1, 0.4, {PsiBlastFX = 0.5, PsiRailFX = 0.5}, 0},
            {"fire building up", "firestart_loop.jan", 2, 2, {FireStartFX = 4.5}, 0},
            {"fire", "firestart_end.jan", 0, 0.4, {FireStartExplodeFX = 0.6}, 0},
            {"hit", "damagefront_medium.jan", 8192, 0.5, {RazDamageFX = 0.4}, 0},
            {"knocked out", "death.jan", 0, 2, {RazPreDeathFX = 1.9}, 0},
            {"back again", "respawn.jan", 0, 1.5, {RazRespawnFX = 1.6}, 0},
            {"up a ledge", "climbledge.jan", 0, 0.6, {LedgeDirtFX = 1.4}, 0},
            {"duster", "standstill.jan", 4096, 2, {DusterEndFX = 2.4}, 0},
        }
        for _, rate in ipairs({{60, 3}, {144, 3}, {240, 5}, {30, 2}, {20, 1}}) do
            speed(rate[1], rate[2])
            for _, m in ipairs(moves) do
                local what = m[1] .. " at " .. rate[1] .. " frames a second"
                fresh()
                for again = 1, 2 do
                    play({p1 = {dir .. m[2], m[3]}}, m[4])
                    play({p1 = {dir .. "standstill.jan"}}, 6)
                    for class, least in pairs(m[5]) do
                        assert(count(class) == again, what .. ": " .. class .. " played " .. count(class) .. " times")
                        assert(seen[class].time >= least * again, what .. ": " .. class .. " showed for " .. seen[class].time)
                    end
                    for class in pairs(seen) do assert(m[5][class] or class == "FireStartFX", what .. ": also " .. class) end
                    assert(#waves == m[6] * again, what .. ": waves " .. #waves)
                    assert(#playing() == 0, what .. " left something behind")
                    assert(next(__psycoop_fx_live) == nil)
                end
            end
        end
        assert(errors == 0)
    )");
}

// The next one counts at once if the player's game says it's a new one
void test_moves_in_a_row() {
    run(R"(
        for i = 1, 3 do play({p1 = {"anims/dartnew/doublejump.jan#" .. i, 512}}, 0.3) end
        assert(count("BallPopFX") == 3 and count("PsiBallRingsBounceFX") == 3)
        for i = 1, 3 do play({p1 = {"anims/dartnew/palmbomb_end.jan#" .. i, 2048}}, 0.3) end
        assert(count("PalmBombFX") == 3)
        -- Another player's moves are their own
        play({p1 = {"", 0}, p2 = {"anims/dartnew/palmbomb_end.jan#3", 2048}}, 0.1)
        assert(count("PalmBombFX") == 4)
        -- The slam begins with the arm, and nothing on the ground until it lands
        fresh()
        play({p1 = {"anims/dartnew/palmbomb_start.jan", 2048}}, 0.3)
        play({p1 = {"anims/dartnew/palmbomb_loop.jan", 2048}}, 0.3)
        play({p1 = {"anims/dartnew/bubblebomb_loop.jan", 512}}, 0.3)
        assert(next(seen) == nil)
    )");
}

// Issue 268: rings stayed under other players. A flag that stays on after the last packet does nothing on its own.
void test_no_rings_stay() {
    run(R"(
        for _, flag in ipairs({4, 16, 32, 256, 512, 1024, 2048, 8192, 32768, 131072, 262143 - 65536 - 64 - 4096 - 128 - 8 - 2 - 1}) do
            play({p1 = {"anims/dartnew/standstill.jan"}}, 5)
            assert(#playing() == 0)
            fresh()
            play({p1 = {"anims/dartnew/standstill.jan", flag}}, 20)
            assert(count("PsiBallRingsFX") == 0, "rings that never end")
            assert(count("PsiBallRingsBounceFX") <= 1, "rings again and again")
            assert(#playing() == 0, "still there after 20 seconds with flag " .. flag)
        end
        for _, anim in ipairs({"doublejump", "bubblebomb_end", "palmbomb_end", "death", "respawn", "climbledge", "damageback", "melee/crane"}) do
            play({p1 = {"anims/dartnew/standstill.jan"}}, 5)
            fresh()
            play({p1 = {"anims/dartnew/" .. anim .. ".jan#5"}}, 20)
            assert(next(seen) ~= nil, anim .. " shows nothing")
            for class, s in pairs(seen) do assert(s.count == 1, class) end
            assert(#playing() == 0, anim .. " is still there")
        end
        assert(errors == 0)
    )");
}

void test_leaving() {
    run(R"(
        local all_moves = {p1 = {"anims/dartnew/firestart_loop.jan", 2 + 4096}, p2 = {"anims/dartnew/palmbomb_end.jan"}}
        play(all_moves, 0.5)
        assert(#playing() == 3 and __psycoop_fx_shock.p2)
        local wave = __psycoop_fx_shock.p2
        __psycoop_cleanup_actor_fx("p2")
        assert(#playing() == 2 and IsDead(wave) == 1)
        __psycoop_cleanup_actor_fx("p1") -- at once, not after it has faded
        assert(#playing() == 0 and next(__psycoop_fx_live) == nil)
        __psycoop_cleanup_actor_fx("p1")
        -- Someone new in the same place starts clean
        fresh()
        play({p2 = {"anims/dartnew/palmbomb_end.jan"}}, 0.1)
        assert(count("PalmBombFX") == 1 and #waves == 1)

        -- An effect that the game took away in the meantime isn't touched
        local fx = seen.PalmBombFX.last
        KillScript(fx)
        KillScript(__psycoop_fx_shock.p2)
        play({p2 = {"anims/dartnew/standstill.jan"}}, 5)
        play({p2 = {"anims/dartnew/palmbomb_end.jan"}}, 0.1)
        assert(count("PalmBombFX") == 2 and #waves == 2 and errors == 0)
    )");
    // On a new level the old effects are forgotten, not stopped: they went with their level
    const std::string lua = all_helpers();
    const auto change = lua.find("if __psycoop_level ~= __psycoop_prev_level then");
    const auto same = lua.find("__psycoop_level_age = __psycoop_level_age + (__psycoop_steps or 1)", change);
    PSY_CHECK(change != std::string::npos && same != std::string::npos);
    const std::string reset = lua.substr(change, same - change);
    for (const char* table : {"fx_live", "fx_moves", "fx_clock", "fx_shock"})
        PSY_CHECK(reset.find(std::string("__psycoop_") + table + " = {}") != std::string::npos);
    PSY_CHECK(reset.find("reap_fx") == std::string::npos && reset.find("clear_fx") == std::string::npos);
}

void test_full_room() {
    run(R"(
        local busy = {{"firestart_loop.jan", 2 + 1 + 4096}, {"psiblast.jan", 1}, {"palmbomb_end.jan", 2048}, {"doublejump.jan", 512},
                      {"damagefront.jan", 8192}, {"melee/crane.jan", 1024}, {"confusionbomb.jan", 128}, {"standstill.jan", 0}}
        local most = 0
        for turn = 1, 40 do
            local players = {}
            for id = 1, 11 do
                local m = busy[(turn + id * 3) % #busy + 1]
                players["p" .. id] = {"anims/dartnew/" .. m[1] .. "#" .. turn, m[2]}
            end
            for i = 1, 15 do
                frame(players)
                most = math.max(most, #playing())
            end
        end
        assert(most > 4 and most <= 16, "at once: " .. most)
        assert(errors == 0)

        -- One player's powers don't push out another's slam
        play({}, 6)
        assert(#playing() == 0)
        fresh()
        play({p1 = {"anims/dartnew/palmbomb_end.jan"}, p2 = {"anims/dartnew/firestart_loop.jan", 1 + 2 + 4096}}, 1.5)
        assert(seen.PalmBombFX.count == 1 and seen.PalmBombFX.time > 1.4, seen.PalmBombFX.time)

        -- Too far away to see
        play({}, 6)
        fresh()
        Global.player.x = 7000
        play({p1 = {"anims/dartnew/palmbomb_end.jan#2"}}, 0.2)
        assert(next(seen) == nil)
    )");
}

// An effect that fails to stop is given back all the same, and the rest of the frame goes on
void test_an_effect_that_fails() {
    run(R"(
        __psycoop_level = "CAKC"
        __psycoop_show_cloud("CAKC", "1:0:0:0")
        assert(count("ConfusionBombFX") == 1)
        play({p1 = {"anims/dartnew/standstill.jan"}}, 6)
        assert(errors == 0, errors .. " errors after a confusion throw")
        play({p1 = {"anims/dartnew/palmbomb_end.jan"}}, 0.1)
        seen.PalmBombFX.last.stop = function() error("broken") end
        play({p1 = {"anims/dartnew/standstill.jan"}}, 6)
        assert(errors == 0 and next(__psycoop_fx_live) == nil and #playing() == 0, errors)
    )");
}

// Rolling and shielding follow the player, then stop and fade when the move ends.
void test_following_rings() {
    run(R"(
        play({p1 = {"anims/dartnew/walk.jan", 65536}}, 1)
        assert(count("PsiBallRingsFX") == 1)
        assert(seen.PsiBallRingsFX.last.y == 15)
        play({p1 = {"anims/dartnew/walk.jan", 65536, 120, 50, -80}}, 0.2)
        local ball = seen.PsiBallRingsFX.last
        assert(ball.x == 120 and ball.y == 65 and ball.z == -80 and count("PsiBallRingsFX") == 1)
        play({p1 = {"anims/dartnew/standstill.jan", 0}}, 5)
        assert(#playing() == 0 and count("PsiBallRingsFX") == 1)
        fresh()
        play({p1 = {"anims/dartnew/walk.jan", 64}}, 1)
        assert(count("PsiShieldFX") == 1 and seen.PsiShieldFX.last.y == 55)
        play({p1 = {"anims/dartnew/walk.jan", 64, -60, 20, 110}}, 0.2)
        local shield = seen.PsiShieldFX.last
        assert(shield.x == -60 and shield.y == 75 and shield.z == 110 and count("PsiShieldFX") == 1)
        play({p1 = {"anims/dartnew/standstill.jan", 0}}, 5)
        assert(#playing() == 0 and count("PsiShieldFX") == 1)
        fresh()
        __psycoop_level = "BVRB"
        play({p1 = {"anims/dartnew/walk.jan", 64}}, 0.1)
        assert(count("BVPsiShieldFX") == 1 and errors == 0)
    )");
}

// The cloud of a Confusion grenade shows where it went off, not where the player stands
void test_remote_rail_effects() {
    run(R"(
        for _, item in ipairs({{"BBA1", "RailSlideMetalFX"}, {"CAMA", "RailSlideWoodFX"},
                               {"LOMA", "RailSlideElectroFX"}, {"SACU", "RailSlideSACUFX"}}) do
            __psycoop_level = item[1]
            fresh()
            play({p1 = {"anims/dartnew/railslideflat.jan", 0, 10, 20, 30}}, 1)
            assert(count(item[2]) == 1, item[1])
            play({p1 = {"anims/dartnew/standstill.jan"}}, 6)
            assert(#playing() == 0 and next(__psycoop_fx_live) == nil)
        end
        -- Mixed or unknown levels cannot identify the rail material remotely.
        assert(__psycoop_rail_fx("CAKC") == nil)
        assert(__psycoop_rail_fx("UNKNOWN") == nil)
        assert(errors == 0)
    )");
}

void test_confusion() {
    run(R"(
        floor = function(n) return math.floor(n) end
        local sent, near, looks = {}, {}, 0
        function __psycoop_queue_world_event(kind, level, key, value) sent[#sent + 1] = kind .. " " .. level .. " " .. key .. " " .. value end
        function ForEachEntityInRadius(x, y, z, r, cb)
            looks = looks + 1
            for _, e in ipairs(near) do if math.abs((e.x or 0) - x) <= r then cb(e) end end
        end
        function GetOrientation() return 0, math.pi / 2, 0 end
        local raz = {x = 100, y = 0, z = 0}
        local grenade = {Type = "Global.Props.ConfusionGrenade", x = 0, y = 0, z = 0, booms = 0}
        function grenade:explode() self.booms = self.booms + 1 return "boom" end
        local function act(anim, seconds)
            for i = 1, math.ceil(seconds * 60) do
                for run = 1, 3 do __psycoop_watch_own_throw(raz, "anims/dartnew/" .. anim .. ".jan") end
                frame({})
            end
        end
        __psycoop_level, __psycoop_local_slot = "CAKC", 2
        near = {raz, {Type = "Global.Props.Crate", explode = function() end}, grenade}
        act("standstill", 1) assert(looks == 0)
        for throw = 1, 3 do
            sent, near[3] = {}, nil
            act("confusionbomb", 0.3) near[3], grenade.x, grenade.y, grenade.z = grenade, 100, 0, 0
            act("confusionbomb", 0.5) act("standstill", 1) assert(#sent == 0)
            grenade.x, grenade.y, grenade.z = 1500.7, -20.5, -300 * throw
            assert(grenade:explode() == "boom" and grenade.booms == throw)
            assert(#sent == 1 and sent[1] == "FX CAKC CLOUD 2:1500:-21:" .. -300 * throw, sent[1])
        end
        -- A hit after the throw doesn't take the cloud away, and an enemy's grenade isn't the player's
        local enemys = {Type = "Global.Props.ConfusionGrenade", x = 150, y = 0, z = 0, explode = function() end}
        sent, near[3] = {}, enemys   -- it's beside the player as the throw starts
        act("confusionbomb", 0.3) near[4], grenade.x = grenade, 100
        act("confusionbomb", 0.2) act("damagefront", 0.5) enemys:explode() assert(#sent == 0)
        grenade:explode() assert(#sent == 1)
        grenade:explode() assert(#sent == 1)   -- an enemy throws the same one again
        near[4] = nil
        act("confusionbomb", 0.3) near[4], grenade.x = grenade, 100
        act("confusionbomb", 0.2) act("standstill", 12) grenade:explode() assert(#sent == 1)
        -- Without a grenade to follow it's in front of the player, unless a hit cut the throw short
        near, sent = {}, {}
        act("confusionbomb", 0.8) act("standstill", 1) assert(#sent == 1 and sent[1] == "FX CAKC CLOUD 2:500:40:0", sent[1])
        act("confusionbomb", 0.3) act("damagefront", 1) assert(#sent == 1)

        -- On the other side: once, at that place, and then it's gone
        for again = 1, 2 do
            fresh()
            __psycoop_show_cloud("CAKC", "1:1500:-21:-300")
            local fx = seen.ConfusionBombFX.last
            assert(fx.x == 1500 and fx.y == -21 and fx.z == -300)
            play({p1 = {"anims/dartnew/confusionbomb.jan", 128}}, 0.8) play({p1 = {"anims/dartnew/standstill.jan"}}, 6)
            assert(count("ConfusionBombFX") == 1 and seen.ConfusionBombFX.time >= 2.5 and #playing() == 0)
        end
        fresh()
        __psycoop_show_cloud("MMI1", "1:0:0:0") __psycoop_show_cloud("CAKC", "2:0:0:0") __psycoop_show_cloud("CAKC", "1:x:0:0")
        assert(next(seen) == nil and errors == 0)
    )");
}

void test_objective_beacon_colors() {
    run(R"(
        __psycoop_ping_ents, __psycoop_ping_pos, __psycoop_ping_labels, __psycoop_ping_ticks = {}, {}, {}, {}
        __psycoop_show_ping(90, 10, 20, 30, "RED", 1.0, 0.35, 0.30)
        local red = __psycoop_ping_ents[90]
        assert(red.on == 1 and red.x == 10 and red.y == 165 and red.z == 30)
        assert(red.r == 1.0 and red.g == 0.35 and red.b == 0.30)
        __psycoop_show_ping(90, 1, 2, 3, "BLUE", 0.30, 0.60, 1.0)
        assert(__psycoop_ping_ents[90] == red and red.r == 0.30 and red.g == 0.60 and red.b == 1.0)
        __psycoop_show_ping(91, 0, 0, 0, "PING")
        local gold = __psycoop_ping_ents[91]
        assert(gold.r == 1.0 and gold.g == 0.85 and gold.b == 0.15)
    )");
}

void test_places_and_other_looks() {
    run(R"(
        play({p1 = {"anims/dartnew/palmbomb_end.jan#1", 2048}}, 0.05)
        assert(seen.PalmBombFX.last.y == 5 and waves[1].y == 5)
        play({p1 = {"anims/dartnew/bubblebomb_end.jan#2", 512 + 65536}}, 0.05) -- on the ball, 100 above the ground
        assert(seen.PalmBombFX.last.y == -95 and waves[2].y == -95)
        -- Black Velvetopia has its own
        __psycoop_level = "BVRB"
        play({p2 = {"anims/dartnew/palmbomb_end.jan", 2048}}, 0.05)
        assert(count("BVPalmBombFX") == 1)
        play({p2 = {"anims/dartnew/hop_water.jan#1", 0, 10, 20, 30}}, 0.1)
        assert(count("BVSplashFX") == 1 and seen.BVSplashFX.last.x == 10 and seen.BVSplashFX.last.y == 25)
        play({p2 = {"anims/dartnew/standstill.jan"}}, 6)
        assert(#playing() == 0 and next(__psycoop_fx_live) == nil)
        __psycoop_level = "CAMA"

        -- A downed teammate glows until they're up, and a revived one for a moment
        play({p1 = {"anims/dartnew/standstill.jan", 131072}}, 1)
        assert(actor_of("p1").glow)
        play({p1 = {"anims/dartnew/standstill.jan"}}, 1)
        assert(not actor_of("p1").glow)
        __psycoop_puppets = {actor_of("p1")}
        __psycoop_show_revived(1)
        play({p1 = {"anims/dartnew/standstill.jan"}}, 0.5)
        assert(actor_of("p1").glow)
        play({p1 = {"anims/dartnew/standstill.jan"}}, 2)
        assert(not actor_of("p1").glow)

        -- The arm, the bubble and the beam last as long at any frame rate
        for _, rate in ipairs({{30, 2}, {60, 3}, {144, 3}}) do
            speed(rate[1], rate[2])
            play({p3 = {"anims/dartnew/doublejump.jan#" .. rate[1], 512}}, 0.1)
            local shown = 0
            while __psycoop_fx_bubble.p3.on == 1 do
                frame({p3 = {"anims/dartnew/standstill.jan"}})
                shown = shown + 1 / rate[1]
            end
            assert(shown > 0.2 and shown < 0.4, shown)
        end
    )");
}

} // namespace

void test_puppet_role_transitions() {
    run(R"(
        local puppet = {}
        __psycoop_puppets, __psycoop_puppet_seeker = {[1] = puppet}, {}
        __psycoop_mode_aura, __psycoop_fx_aura_ticks = {[1] = {}}, {p1 = 10}
        __psycoop_set_puppet_seeker(1, 2)
        assert(not __psycoop_mode_aura[1] and not __psycoop_fx_aura_ticks.p1)
        assert(puppet.glow and __psycoop_role_prefix(__psycoop_puppet_seeker[1]) == "[BOMB] ")
        __psycoop_set_puppet_seeker(1, 1)
        assert(puppet.glow and __psycoop_role_prefix(__psycoop_puppet_seeker[1]) == "[!] ")
        __psycoop_set_puppet_seeker(1, 3)
        assert(puppet.glow and __psycoop_role_prefix(__psycoop_puppet_seeker[1]) == "[SEEKER] ")
        __psycoop_set_puppet_seeker(1, 0)
        assert(not puppet.glow and __psycoop_role_prefix(__psycoop_puppet_seeker[1]) == "")
    )");
}

void test_mode_role_markers() {
    run(R"(
        local spawned = 0
        function __psycoop_spawn_fx_prop(name, mesh)
            assert(mesh == "characters/thoughtbubble.plb")
            spawned = spawned + 1
            return {name = name}
        end
        __psycoop_role_markers = {}
        __psycoop_puppet_seeker, __psycoop_frozen, __psycoop_puppet_ghost = {[1] = 2}, {}, {}
        __psycoop_tick_role_marker(1, 10, 20, 30)
        local marker = __psycoop_role_markers[1].ent
        assert(spawned == 1 and marker.on == 1 and marker.r == 1 and marker.y == 255)
        __psycoop_tick_role_marker(1, 40, 50, 60)
        assert(spawned == 1 and marker.x == 40 and marker.z == 60)
        __psycoop_puppet_seeker[1], __psycoop_frozen[1] = 0, 1
        __psycoop_tick_role_marker(1, 40, 50, 60)
        assert(marker.b == 1 and marker.r == 0.20)
        __psycoop_photo_mode = 1
        __psycoop_tick_role_marker(1, 40, 50, 60)
        assert(marker.on == 0)
        __psycoop_photo_mode, __psycoop_puppet_ghost[1] = 0, 1
        __psycoop_tick_role_marker(1, 40, 50, 60)
        assert(marker.on == 0)
        __psycoop_puppet_ghost[1] = 0
        __psycoop_tick_role_marker(1, 40, 50, 60)
        assert(marker.on == 1 and spawned == 1)
        __psycoop_frozen[1] = nil
        __psycoop_tick_role_marker(1, 40, 50, 60)
        assert(marker.on == 0)
        -- Role 1 also represents disguised seekers, so it must not reveal them.
        __psycoop_puppet_seeker[1] = 3
        __psycoop_tick_role_marker(1, 40, 50, 60)
        assert(marker.on == 1 and marker.r == 1 and marker.g == 0.48 and spawned == 1)
        __psycoop_puppet_seeker[1] = 1
        __psycoop_tick_role_marker(1, 40, 50, 60)
        assert(marker.on == 0)
        __psycoop_puppet_seeker[1] = 3
        __psycoop_tick_role_marker(1, 40, 50, 60)
        __psycoop_photo_mode = 1
        __psycoop_tick_role_marker(1, 40, 50, 60)
        assert(marker.on == 0)
        __psycoop_photo_mode = 0
        __psycoop_clear_role_marker(1)
        assert(dead[marker] and not __psycoop_role_markers[1])
    )");
}

void test_local_hunt_seeker_marker() {
    run(R"(
        Global = {player = {x = 10, y = 20, z = 30}}
        __psycoop_role_markers, __psycoop_puppet_seeker, __psycoop_frozen = {}, {}, {}
        function __psycoop_spawn_fx_prop(name, mesh) return {name = name} end
        __psycoop_set_local_hunt_seeker(0)
        __psycoop_tick_local_hunt_seeker_marker()
        assert(not __psycoop_role_markers[-3])
        __psycoop_set_local_hunt_seeker(1)
        __psycoop_tick_local_hunt_seeker_marker()
        local marker = __psycoop_role_markers[-3].ent
        assert(marker.on == 1 and marker.r == 1 and marker.g == 0.48 and marker.y == 255)
        Global.player.x = 40
        __psycoop_tick_local_hunt_seeker_marker()
        assert(marker.x == 40)
        __psycoop_photo_mode = 1
        __psycoop_tick_local_hunt_seeker_marker()
        assert(marker.on == 0)
        __psycoop_photo_mode = 0
        __psycoop_set_local_hunt_seeker(0)
        assert(dead[marker] and not __psycoop_role_markers[-3])
    )");
}

void test_mode_aura_pulse() {
    run(R"(
        local now, calls, alpha = 0, 0, 0
        function GetGameTimeSecs() return now end
        function SetEntityAuraColor(e, r, g, b, a)
            calls, alpha = calls + 1, a
            e.r, e.g, e.b = r, g, b
        end
        local puppet = {}
        __psycoop_puppet_seeker, __psycoop_frozen = {[1] = 2}, {}
        __psycoop_tick_mode_aura(1, puppet)
        assert(calls == 1 and alpha == 0.55 and puppet.r == 1)
        __psycoop_tick_mode_aura(1, puppet)
        assert(calls == 1) -- repeated updates at the same time are cheap
        now = 0.25
        __psycoop_tick_mode_aura(1, puppet)
        assert(calls == 2 and alpha == 1)
        now = 0.5
        __psycoop_tick_mode_aura(1, puppet)
        assert(calls == 3 and alpha == 0.55)
        __psycoop_puppet_seeker[1], __psycoop_frozen[1] = 0, 1
        __psycoop_tick_mode_aura(1, puppet)
        assert(calls == 4 and puppet.b == 1 and puppet.r == 0.20)
        __psycoop_frozen[1] = nil
        __psycoop_tick_mode_aura(1, puppet)
        assert(calls == 4 and not __psycoop_mode_aura[1])
        __psycoop_puppet_seeker[1] = 2
        __psycoop_tick_mode_aura(1, puppet)
        dead[puppet] = 1
        __psycoop_tick_mode_aura(1, puppet)
        assert(calls == 5 and not __psycoop_mode_aura[1])
        dead[puppet] = nil
        floor = nil
        __psycoop_tick_mode_aura(1, puppet)
        assert(calls == 5) -- Keep the steady role aura if floor is unavailable.
    )");
}


void test_emote_duration_units() {
    run(R"(
        __psycoop_puppets = {[1] = {}}
        __psycoop_puppet_anims = {}
        __psycoop_puppet_emote_ticks = {}
        __psycoop_puppet_seeker = {}
        __psycoop_local_emote_fx("test", 140)
        __psycoop_remote_emote_fx(1, "test", 140)
        assert(__psycoop_local_emote_ticks == 140)
        assert(__psycoop_puppet_emote_ticks[1] == __psycoop_local_emote_ticks)
        __psycoop_local_emote_fx(nil)
        __psycoop_remote_emote_fx(1, nil)
        assert(__psycoop_local_emote_ticks == 66 and __psycoop_puppet_emote_ticks[1] == 66)
    )");
}

void test_remote_melee_combo_arms() {
    run(R"(
        local cases = {
            {"Melee/Chop1.jan#1", 1024, "arm_chop1.jan"},
            {"Melee/Chop2.jan#2", 1024, "arm_chop2.jan"},
            {"Melee/Crane.jan#3", 1024, "arm_crane.jan"},
            {"Melee/Jab2.jan#4", 1024, "arm_chop2.jan"},
            {"Melee/Uppercut.jan#5", 1024, "arm_crane.jan"},
            {"other_attack.jan#6", 1024, "arm_chop1.jan"},
            {"Melee/PalmBomb_Start.jan#7", 3072, "arm_palmbomb_start.jan"},
        }
        for _, move in ipairs(cases) do
            frame({p1 = {move[1], move[2]}})
            local arm = __psycoop_fx_fist.p1
            assert(arm.on == 1 and arm.animation == "anims/dartnew/meleearms/" .. move[3],
                   "wrong arm animation for " .. move[1] .. ": " .. tostring(arm.animation))
        end
        local arm = __psycoop_fx_fist.p1
        __psycoop_cleanup_actor_fx("p1")
        assert(dead[arm] and not __psycoop_fx_fist.p1)
    )");
}

void test_invisibility_cleanup() {
    run(R"(
        play({p1 = {"anims/dartnew/standstill.jan", 8}}, 0.1)
        local first = actor_of("p1")
        assert(first.alpha == 0.25)
        __psycoop_sync_actor_fx("p1", first, 0, 0, 0, 0, 0, 0, "standstill", 0, 0)
        assert(first.alpha == 1 and not __psycoop_fx_invis_actor.p1)
        __psycoop_sync_actor_fx("p1", first, 0, 0, 0, 0, 0, 0, "standstill", 0, 8)
        assert(first.alpha == 0.25)
        local replacement = {}
        __psycoop_sync_actor_fx("p1", replacement, 0, 0, 0, 0, 0, 0, "standstill", 0, 8)
        assert(first.alpha == 1 and replacement.alpha == 0.25)
        __psycoop_cleanup_actor_fx("p1")
        assert(replacement.alpha == 1 and not __psycoop_fx_invis_actor.p1)
        __psycoop_sync_actor_fx("p1", replacement, 0, 0, 0, 0, 0, 0, "standstill", 0, 8)
        dead[replacement] = 1
        __psycoop_cleanup_actor_fx("p1")
        assert(not __psycoop_fx_invis_actor.p1)
    )");
}

int main() {
    test_invisibility_cleanup();
    test_remote_melee_combo_arms();
    test_each_move();
    test_moves_in_a_row();
    test_no_rings_stay();
    test_leaving();
    test_full_room();
    test_an_effect_that_fails();
    test_following_rings();
    test_remote_rail_effects();
    test_confusion();
    test_places_and_other_looks();
    test_objective_beacon_colors();
    test_puppet_role_transitions();
    test_mode_aura_pulse();
    test_mode_role_markers();
    test_local_hunt_seeker_marker();
    test_emote_duration_units();
    std::cout << "test_remote_effects: ok\n";
}
