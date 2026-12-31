// Going down in co-op and being rescued: several games run the combat scripts at once and tell each other what happens.

#include "adapter/lua_bridge_script.h"

extern "C" {
#include "lauxlib.h"
#include "lualib.h"
}

#include <cstdio>
#include <cstdlib>
#include <string>

using namespace psycoop;

namespace {

const char* const kGames = R"(
    now, fps, delay, games, mail = 0, 60, 0.05, {}, {}
    function start(slot, x)
        local g = {slot = slot, x = x, paused = false, said = {}, seen = {}, on = true}
        local raz = {stats = {psiHealth = 8, maxHealth = 8}, Name = "Dart"}
        raz.subtractHealth = function(self, n)
            self.stats.psiHealth = math.max(0, self.stats.psiHealth - n)
            if self.stats.psiHealth == 0 then g.died = now end
        end
        raz.addHealth = function(self, n) self.stats.psiHealth = self.stats.psiHealth + n end
        local e = {next = next, type = type, tostring = tostring, tonumber = tonumber, strfind = string.find, strsub = string.sub,
            strlower = string.lower, gsub = string.gsub, floor = function(n) return n // 1 | 0 end, sqrt = math.sqrt, abs = math.abs,
            Global = {player = raz}}
        e.GetGameTimeSecs = function() return now end
        e.IsDead = function() return 0 end
        e.GetPosition = function(o)
            for _, other in ipairs(games) do if o == other.raz then return other.x, 0, 0 end end
            return o.x, 0, 0
        end
        e.GetOrientation = function(o) return 0, 0, 0 end
        e.SetOrientation = function() end
        e.PausePlayerControls = function(on) g.paused = on == 1 end
        e.DisplayText = function() end
        for _, c in ipairs(chunks) do assert(load(c, "chunk", "t", e))() end
        for _, name in ipairs({"tick_shared_tweaks", "tick_one_hit_ko", "tick_power_loadout", "tick_sky_drop", "play_sfx", "enemy_scan_cb"}) do
            e["__psycoop_" .. name] = function() end
        end
        e.__psycoop_clean_field = function(s) return s end
        e.__psycoop_show_revived = function(id) g.glow = id end
        e.__psycoop_hud_msg = function(m) table.insert(g.said, m) end
        e.__psycoop_draw_text = function(x, y, z, text) g.text = text g.seen[text] = true end
        e.__psycoop_is_fighter = function() return 1 end
        e.__psycoop_is_boss_entity = function() return 0 end
        e.__psycoop_queue_world_event = function(kind, level, key, value)
            assert(kind == "REV" and level == "CAKC")
            g.sent = (g.sent or 0) + 1
            for _, o in ipairs(games) do
                if o ~= g then table.insert(mail, {at = now + delay, to = o, key = key, value = value}) end
            end
        end
        e.__psycoop_level, e.__psycoop_level_age, e.__psycoop_local_slot, e.__psycoop_puppet_names = "CAKC", 0, slot, {}
        e.__psycoop_puppets, e.__psycoop_puppet_last_x, e.__psycoop_puppet_last_y, e.__psycoop_puppet_last_z = {}, {}, {}, {}
        g.raz, g.e = raz, e
        function g:down() return self.e.__psycoop_local_downed == 1 end
        function g:hurt(n) self.raz:subtractHealth(n) end
        table.insert(games, g)
        return g
    end
    -- Player 0 hosts the area. Everyone starts with full health, `x` apart.
    function party(n, x)
        games, mail = {}, {}
        for slot = 0, n - 1 do start(slot, slot * x) end
        games[1].e.__psycoop_set_area_host(1)
        wait(0.1)
        return table.unpack(games)
    end
    function wait(sec, each)
        local stop = now + sec
        while now < stop - 0.0001 do
            now = now + 1 / fps
            local rest = {}
            for _, m in ipairs(mail) do
                if m.at > now then table.insert(rest, m) else m.to.e.__psycoop_apply_revive_event("CAKC", m.key, m.value) end
            end
            mail = rest
            for _, g in ipairs(games) do
                g.text = nil
                for _, o in ipairs(games) do
                    if o ~= g then
                        g.e.__psycoop_puppets[o.slot] = not o.away and o.raz or nil
                        g.e.__psycoop_puppet_names[o.slot] = "P" .. o.slot
                        g.e.__psycoop_puppet_last_x[o.slot], g.e.__psycoop_puppet_last_y[o.slot], g.e.__psycoop_puppet_last_z[o.slot] = o.x, 0, 0
                    end
                end
                for run = 1, g.on and 2 or 0 do   -- more than once a frame, like in the game
                    g.e.__psycoop_count_steps()
                    g.e.__psycoop_tick_boss_combat()
                end
            end
            if each and each() then return now end
        end
    end
    -- How long until `g` is up, at most `most` seconds
    function until_up(g, most)
        local from = now
        local at = wait(most, function() return not g:down() end)
        return at and at - from
    end
    function near(a, b, off) return a and math.abs(a - b) < (off or 0.15) end
)";

void run(const char* what, const std::string& body) {
    lua_State* L = luaL_newstate();
    luaL_requiref(L, "_G", luaopen_base, 1);
    luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1);
    luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1);
    luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 1);
    lua_pop(L, 4);
    // From the second passage only the clock is needed
    const std::string polling = kSharedLuaHelperChunk2b;
    const auto clock = polling.find("function __psycoop_count_steps"), clock_end = polling.find("function __psycoop_poll_local");
    if (clock >= clock_end || clock_end == std::string::npos) std::abort();
    const std::string chunks[] = {polling.substr(clock, clock_end - clock), kSharedLuaHelperChunk4, kSharedLuaHelperChunkRevive,
                                  kSharedLuaHelperChunk4b};
    lua_newtable(L);
    int n = 0;
    for (const auto& chunk : chunks) {
        lua_pushstring(L, chunk.c_str());
        lua_rawseti(L, -2, ++n);
    }
    lua_setglobal(L, "chunks");
    for (const std::string& code : {std::string(kGames), body}) {
        if (luaL_dostring(L, code.c_str()) != LUA_OK) {
            std::fprintf(stderr, "%s: %s\n", what, lua_tostring(L, -1));
            std::exit(1);
        }
    }
    lua_close(L);
}

} // namespace

int main() {
    run("a rescue takes the time the host set, at any frame rate", R"(
        for _, rate in ipairs({20, 60, 144}) do
            fps = rate
            for sec = 0, 5 do
                local a, b = party(2, 200)
                for _, g in ipairs(games) do g.e.__psycoop_set_revive_sec(sec) end
                b:hurt(50)
                assert(b:down() and b.paused and b.raz.stats.psiHealth == 1)
                local took = until_up(b, 8)
                assert(near(took, sec), rate .. " fps, " .. sec .. " s: " .. tostring(took))
                assert(not b.paused and b.raz.stats.psiHealth == 4 and not b.died)
                assert(b.said[#b.said] == "P0 revived you!")
                wait(0.2)
                assert(a.said[#a.said] == "You revived P1!" and a.glow == 1 and not a.e.__psycoop_puppet_downed[1])
            end
        end
    )");
    run("everyone sees the same bar", R"(
        local a, b, c = party(3, 200)
        c.x = 5000
        b:hurt(50) wait(1.6)
        assert(b.text == "[ P0 IS REVIVING YOU >>>>>----- ]", b.text)
        assert(a.text == "[ REVIVING >>>>>----- STAY CLOSE ]", a.text)
        assert(c.text == "[ BEING REVIVED >>>>>----- ]", c.text)
        wait(2) assert(not a.text and not b.text and not c.text and c.glow and #c.said == 0)
        assert(b.sent < 20, b.sent)
    )");
    run("downed markers show the current distance", R"(
        local a, b = party(2, 1200)
        b:hurt(50) wait(0.3)
        assert(a.text == "[ DOWNED! 12m - STAY CLOSE TO REVIVE ]", a.text)
        a.x = -300 wait(0.3)
        assert(a.text == "[ DOWNED! 15m - STAY CLOSE TO REVIVE ]", a.text)
        a.e.__psycoop_photo_mode = 1 wait(0.1) assert(not a.text)
    )");
    run("two rescuers aren't faster than one", R"(
        local a, b, c = party(3, 100)
        b:hurt(50) assert(near(until_up(b, 8), 3))
    )");
    run("being hit or walking away starts it over", R"(
        local a, b = party(2, 200)
        b:hurt(50) wait(2.5) a:hurt(1)
        assert(near(until_up(b, 8), 3.05))
        b:hurt(50) wait(2.5) a.x = -400 wait(1)
        assert(b:down() and b.text:find("STAY CLOSE") and a.text == "[ DOWNED! 6m - STAY CLOSE TO REVIVE ]", a.text)
        a.x = 0 assert(near(until_up(b, 8), 3))
        -- Someone else's wound doesn't matter, and a small step doesn't either
        local a, b, c = party(3, 200)
        c.x = 5000 b:hurt(50) wait(1.5) c:hurt(1) a.x = -60
        assert(near(until_up(b, 8), 1.5))
    )");
    run("being hit before hearing that the rescue started", R"(
        delay = 0.2
        local a, b = party(2, 100)
        b:hurt(50) wait(0.1) a:hurt(1)
        assert(near(until_up(b, 8), 3.35, 0.15))
    )");
    run("two players side by side can lose", R"(
        local a, b = party(2, 100)
        b:hurt(50) wait(1) a:hurt(50)
        assert(a.died and not a:down() and b:down())
        local from = now
        wait(4) assert(b.died and near(b.died - from, 2.05, 0.2) and not b:down() and not b.paused, tostring(b.died))
        assert(b.seen["[ DOWNED! NOBODY IS LEFT TO HELP ]"])
        -- With three, the last one ends it for both
        local a, b, c = party(3, 100)
        a:hurt(50) wait(0.5) b:hurt(50) wait(0.5) assert(a:down() and b:down()) c:hurt(50) wait(3)
        assert(a.died and b.died and c.died)
    )");
    run("the time left", R"(
        local a, b = party(2, 5000)
        b:hurt(50) wait(19.8) assert(b:down()) wait(0.4) assert(b.died and not b:down() and not b.paused)
        -- It stands still during a rescue
        a, b = party(2, 5000)
        b:hurt(50) wait(18) a.x = b.x assert(near(until_up(b, 8), 3) and not b.died)
        -- A teammate who leaves the area can't help
        a, b = party(2, 5000)
        b:hurt(50) wait(5) a.away = true wait(2.3) assert(b.died)
    )");
    run("coming later, and games that stop", R"(
        local a, b, c = party(3, 3000)
        b:hurt(50) wait(0.2) c.e.__psycoop_reset_boss_combat() assert(not c.e.__psycoop_puppet_downed[1])
        wait(1.2) assert(c.e.__psycoop_puppet_downed[1] == 1)
        b.on = false wait(4) assert(c.e.__psycoop_puppet_downed[1] == 1) wait(1.5) assert(not c.e.__psycoop_puppet_downed[1])
        b.on = true wait(1.2) assert(c.e.__psycoop_puppet_downed[1] == 1)
    )");
    run("saying you're down doesn't keep enemies away for long", R"(
        local a = party(2, 5000)
        local function say(what, seconds)
            for i = 1, seconds do a.e.__psycoop_apply_revive_event("CAKC", what, "1") wait(1) end
        end
        local function spared() return a.e.__psycoop_enemies_spare(1) == 1 end
        assert(not spared()) say("DOWN", 38) assert(spared()) say("DOWN", 4) assert(not spared())
        assert(a.e.__psycoop_puppet_downed[1] == 1)   -- they can still be rescued
        -- Getting up for a moment doesn't start it over, and time on their feet does
        say("UP", 1) assert(not spared()) say("DOWN", 2) assert(not spared())
        say("UP", 1) wait(60) say("DOWN", 20) assert(spared())
    )");
    run("settings and menus", R"(
        local a, b = party(2, 5000)
        b:hurt(50) wait(0.2) b.e.__psycoop_set_coop_revive(0) wait(0.2)
        assert(not b:down() and not b.paused and not a.e.__psycoop_puppet_downed[1] and not a.glow and #a.said == 0)
        b:hurt(50) assert(b.died)
        -- A menu that's open keeps the controls until it closes
        a, b = party(2, 100)
        b:hurt(50) b.e.__psycoop_controls_held, b.e.__psycoop_game_paused = 1, 1
        until_up(b, 8) assert(b.paused and not b.e.__psycoop_game_paused)
    )");
    run("enemies go for who is standing", R"(
        local a, b = party(2, 1000)
        local boss = {Name = "Dragon", x = 0, rTarget = a.raz}
        a.e.__psycoop_tracked_enemies.Dragon = boss
        wait(1) assert(boss.rTarget == a.raz)
        a:hurt(50) wait(0.5) assert(a:down() and boss.rTarget == b.raz)       -- the area's host is down
        b.x = 0 until_up(a, 8) b.x = 1000 wait(0.5)
        boss.x = 1000 a.e.__psycoop_boss_rot_idx = 1 wait(0.5) assert(boss.rTarget == b.raz)
        b:hurt(50) wait(0.5) assert(b:down() and boss.rTarget == a.raz)       -- the other player is down
        a.e.__psycoop_local_downed, a.e.__psycoop_downed_ticks = 1, 600
        boss.rTarget = b.raz wait(0.5) assert(boss.rTarget == b.raz)          -- everyone is
    )");
    std::puts("test_coop_revive passed");
}
