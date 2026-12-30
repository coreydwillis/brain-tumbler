// Playable characters stand on the ground and fit on the screen: size and height of the model.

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

void run(const std::string& script) {
    lua_State* L = luaL_newstate();
    luaL_requiref(L, "_G", luaopen_base, 1);
    lua_pop(L, 1);
    luaL_requiref(L, "string", luaopen_string, 1);
    lua_pop(L, 1);
    // For scripts that take only a part of the helpers
    luaL_dostring(L, "function __psycoop_countdown(t) return t > 1 and t - 1 or 0 end");
    const bool ok = luaL_dostring(L, script.c_str()) == LUA_OK;
    if (!ok) std::cerr << lua_tostring(L, -1) << "\n";
    PSY_CHECK(ok);
    lua_close(L);
}

void test_scale_and_lift() {
    const std::string lua = all_helpers();
    const auto begin = lua.find("function __psycoop_scale_entity");
    const auto end = lua.find("function __psycoop_set_player_scale");
    const auto size = lua.find("function PsyCoopTweakSize");
    const auto size_end = lua.find("function PsyCoopTweakPlayer(");
    PSY_CHECK(size != std::string::npos && size_end != std::string::npos && size < size_end);
    PSY_CHECK(begin != std::string::npos && end != std::string::npos && begin < end);
    run(R"(
        local bones, object = 1, 1
        function SetSkeletonScale(e, s) bones = s end
        function SetScale(e, s) object = s end
    )" + lua.substr(size, size_end - size) + lua.substr(begin, end - begin) + R"(
        -- The game multiplies the two sizes, so only one may be set
        __psycoop_scale_entity({}, 0.5)
        assert(bones * object == 0.5)
        SetSkeletonScale = nil
        bones = 1
        __psycoop_scale_entity({}, 0.5)
        assert(bones * object == 0.5)

        local lift = __psycoop_ground_lift
        local sit = "anims/jasper/breathidle.jan"
        local fly = "anims/jasper/flyidle.jan"
        assert(__psycoop_anim_lift[sit] == 166)
        assert(lift("local", "anims/lili/lili_waitcycle.jan", 1) == 0) -- stands on the ground already
        assert(lift("local", nil, nil) == 0)
        assert(lift(1, sit, 0.5) == 83)              -- raised at once when it appears, at its drawn size
        local a = lift(1, fly, 0.5)
        assert(a > 83 and a < 239)                   -- then moves there over a few frames
        for i = 1, 30 do a = lift(1, fly, 0.5) end
        assert(a == 239)
        for i = 1, 30 do a = lift(1, "", 0.5) end
        assert(a == 0)
        __psycoop_player_scale_pct = 50              -- the host's Character Scale
        assert(lift(2, sit, 0.5) == 41.5)
        __psycoop_player_scale_pct = 400
        assert(lift(3, sit, 1) == 166 * 1.75)
    )");
}

// The game shows nothing for DrawText from here, so a label is a DisplayText where the point is on screen
void test_labels_over_heads() {
    const std::string lua = all_helpers();
    const auto begin = lua.find("function __psycoop_label_text");
    const auto end = lua.find("function __psycoop_draw_hud");
    PSY_CHECK(begin != std::string::npos && end != std::string::npos && begin < end);
    run(R"lua(
        strfind, gsub, strbyte, strchar, strlen = string.find, string.gsub, string.byte, string.char, string.len
        local shown, made, removed = {}, 0, 0
        __psycoop_level = "CAKC"
        function GetCameraPosition() return 0, 0, 0 end
        function GetCameraViewVector() return 0, 0, 1 end
        function WorldCoordsToScreen(x, y, z) return 320 + 640 * x / z, 240 - 480 * y / z end
        function DisplayText(text, sx, sy) made = made + 1 shown[made] = {text = text, x = sx, y = sy} return made end
        function RemoveText(h) assert(shown[h]) shown[h] = nil removed = removed + 1 end
        local function count() local n, k = 0, next(shown, nil) while k do n, k = n + 1, next(shown, k) end return n end
        )lua" + lua.substr(begin, end - begin) + R"lua(
        local function frame(all)
            __psycoop_sweep_labels()
            local i = 1
            while all and all[i] do __psycoop_draw_text(all[i][1], 100, 1000, all[i][2]) i = i + 1 end
        end
        frame({{0, "Bob"}})
        assert(made == 1 and shown[1].x == 320 and shown[1].y == 192 and shown[1].text == "Bob")
        -- Standing still, the text is left as it is, and moving it takes the old one down
        frame({{0, "Bob"}})
        assert(made == 1 and removed == 0)
        frame({{100, "Bob"}})
        assert(made == 2 and removed == 1 and count() == 1 and shown[2].x == 384)
        -- Two the same are two labels
        frame({{100, "Bob"}, {-100, "Bob"}})
        assert(count() == 2)
        -- What nothing draws any more goes away
        frame()
        frame()
        assert(count() == 0)
        -- Behind the camera and off the screen
        __psycoop_draw_text(0, 0, -1000, "behind")
        __psycoop_draw_text(5000, 0, 1000, "aside")
        assert(count() == 0)
        -- Nothing is removed that a level load already took
        frame({{0, "Bob"}})
        shown = {}
        __psycoop_level = "CAMA"
        frame()
        assert(count() == 0)
        -- What the game would read as one of its own lines, and what its font can't show
        assert(__psycoop_label_text("/GLZF000TO/") == "\\GLZF000TO\\")
        assert(__psycoop_label_text("try /returncp") == "try /returncp")
        assert(__psycoop_label_text("Ren\195\169\194\169 \230\151\165") == "Ren\233\169 ?")
    )lua");
}

void test_both_kinds_are_raised() {
    const std::string lua = all_helpers();
    PSY_CHECK(lua.find("__psycoop_ground_lift(\"local\", __psycoop_local_avatar_anim, __psycoop_local_visual_scale)") != std::string::npos);
    PSY_CHECK(lua.find("__psycoop_ground_lift(id, __psycoop_puppet_anims[id], __psycoop_puppet_visual_scale[id])") != std::string::npos);
    PSY_CHECK(lua.find("SetPosition(puppet, x, y, z)") == std::string::npos);
    PSY_CHECK(lua.find("SetPosition(__psycoop_local_avatar, x, y, z)") == std::string::npos);
}

// Live scenes show the chosen character unless the player turned that off. The door jump on the brain is a
// cutscene too, and always shows them.
void test_visible_in_scenes() {
    const std::string lua = all_helpers();
    const auto begin = lua.find("local in_cs = (");
    const auto end = lua.find("if SetVelocity then SetVelocity(__psycoop_local_avatar", begin);
    PSY_CHECK(begin != std::string::npos && end != std::string::npos);
    run(R"(
        local seen = {}
        function __psycoop_set_ent_visible(e, on) seen[e] = on end
        local p = "raz"
        __psycoop_local_avatar = "milkman"
        local function frame(level, playing)
            __psycoop_level = level
            Global = {cutsceneScript = {cutscenePlaying = playing}}
            )" + lua.substr(begin, end - begin) + R"(
        end
        __psycoop_cutscene_character = 1
        frame("CAMA", 1)
        assert(seen.milkman == 1 and seen.raz == 0)
        __psycoop_cutscene_character = 0
        frame("STMU", 0)
        assert(seen.milkman == 1 and seen.raz == 0)
        frame("STMU", 1) -- jumping through the door
        assert(seen.milkman == 1 and seen.raz == 0)
        frame("CAMA", 1)
        assert(seen.milkman == 0 and seen.raz == 1)
        frame("CAMA", 0)
        assert(seen.milkman == 1 and seen.raz == 0)
        -- A scene that hides the player shows neither of them, whatever the setting
        __psycoop_scene_hid_player = 1
        frame("CAMA", 1)
        assert(seen.milkman == 0 and seen.raz == 0)
        __psycoop_cutscene_character = 1
        frame("CAMA", 1)
        assert(seen.milkman == 0 and seen.raz == 0)
        frame("CAMA", 0) -- it's only for the scene
        assert(seen.milkman == 1 and seen.raz == 0)
        __psycoop_scene_hid_player = 0
        frame("CAMA", 1)
        assert(seen.milkman == 1 and seen.raz == 0)
    )");
    // It's on until the setting arrives, which is after a level's scripts load
    PSY_CHECK(lua.find("if __psycoop_cutscene_character == nil then __psycoop_cutscene_character = 1 end") != std::string::npos);
}

// The game hiding the player is told apart from us hiding Raz behind the chosen character
void test_who_hid_the_player() {
    const std::string lua = all_helpers();
    const auto hook = lua.find("if SetEntityVisible and not __psycoop_orig_set_visible then");
    const auto hook_end = lua.find("if Global and Global.cutsceneScript and not", hook);
    const auto show = lua.find("function __psycoop_set_ent_visible");
    const auto show_end = lua.find("function __psycoop_make_visual_only", show);
    PSY_CHECK(hook != std::string::npos && hook_end != std::string::npos && show != std::string::npos && show_end != std::string::npos);
    run(R"(
        local seen = {}
        function SetEntityVisible(ent, vis) seen[ent] = vis end
        local function actor()
            return {makeVisible = function(self) SetEntityVisible(self, 1) end, makeInvisible = function(self) SetEntityVisible(self, 0) end}
        end
        local raz, lili = actor(), actor()
        Global = {player = raz}
        __psycoop_scene_hid_player, __psycoop_own_visible = 0, 0
        )" + lua.substr(hook, hook_end - hook) + lua.substr(show, show_end - show) + R"(
        __psycoop_set_ent_visible(raz, 0)
        assert(seen[raz] == 0 and __psycoop_scene_hid_player == 0)
        raz:makeInvisible() -- a scene
        assert(__psycoop_scene_hid_player == 1)
        __psycoop_set_ent_visible(raz, 1)
        __psycoop_set_ent_visible(raz, 0)
        assert(__psycoop_scene_hid_player == 1)
        lili:makeVisible() -- someone else
        assert(seen[lili] == 1 and __psycoop_scene_hid_player == 1)
        raz:makeVisible()
        assert(seen[raz] == 1 and __psycoop_scene_hid_player == 0)
        __psycoop_set_ent_visible(nil, 0)
        SetEntityVisible(raz, 0)
        assert(__psycoop_scene_hid_player == 1)
    )");
}

// Raz's animations in a scene move the chosen character, without their jump, attack and hurt sounds
void test_quiet_in_scenes() {
    const std::string lua = kSharedLuaHelperChunk2b;
    const auto begin = lua.find("function __psycoop_in_live_scene");
    const auto end = lua.find("function __psycoop_poll_player_stats", begin);
    PSY_CHECK(begin != std::string::npos && end != std::string::npos);
    run(R"(
        function __psycoop_scene_playing() return __psycoop_in_cutscene or 0 end
        local sounds, playing = {}, ""
        function LoadAnim(e, anim) playing = anim return 1 end
        function __psycoop_play_random_sfx(s) sounds[#sounds + 1] = s end
        local function is(word) return function(a) return a == word and 1 or 0 end end
        __psycoop_is_hurt_anim, __psycoop_is_combat_or_psi_anim, __psycoop_is_jump_anim = is("hurt"), is("punch"), is("jump")
        __psycoop_is_moving_anim, __psycoop_is_land_anim, __psycoop_is_levitate_ball_anim = is("walk"), is("land"), is("ball")
        function __psycoop_anim_seq_tag() return "" end
        __psycoop_px, __psycoop_py, __psycoop_pz, __psycoop_prev_px, __psycoop_prev_py, __psycoop_prev_pz = 0, 0, 0, 0, 0, 0
        __psycoop_local_avatar, __psycoop_local_avatar_anim, __psycoop_local_avatar_action_seq = {}, "", ""
        __psycoop_local_avatar_idle_anim, __psycoop_local_avatar_move_anim, __psycoop_local_avatar_jump_anim = "idle", "go", "hop"
        __psycoop_local_avatar_action_anim, __psycoop_local_avatar_hurt_anim, __psycoop_local_avatar_land_anim = "hit", "ow", "thud"
        __psycoop_local_avatar_emote_anim = ""
        __psycoop_local_sfx_jump, __psycoop_local_sfx_attack, __psycoop_local_sfx_hurt, __psycoop_local_sfx_land = "j", "a", "h", "l"
        __psycoop_local_sfx_cd, __psycoop_local_was_jumping, __psycoop_local_jump_hook_fired, __psycoop_local_last_act_sig = 0, 0, 0, ""
        __psycoop_level, __psycoop_cutscene_character = "CAKC", 1
        )" + lua.substr(begin, end - begin) + R"(
        local function act(anim, frames)
            __psycoop_anim = anim
            for i = 1, frames do __psycoop_update_local_avatar() end
            return playing
        end
        local function whole_scene()
            assert(act("walk", 20) == "go" and act("jump", 20) == "hop" and act("land", 20) == "thud")
            assert(act("punch", 20) == "hit" and act("hurt", 20) == "ow" and act("talk", 20) == "idle")
        end
        __psycoop_in_cutscene = 1
        whole_scene()
        assert(#sounds == 0)
        act("punch", 1) act("talk", 1)
        __psycoop_in_cutscene = 0
        act("jump", 1) -- the first move after the scene is heard
        assert(#sounds == 1 and sounds[1] == "j")
        act("talk", 20)
        __psycoop_in_cutscene, sounds = 1, {}
        __psycoop_level = "STMU" -- the jump through a door on the brain keeps its sound
        whole_scene()
        assert(#sounds > 0)
        __psycoop_level, __psycoop_in_cutscene, sounds = "CAKC", 0, {}
        act("talk", 20)
        whole_scene()
        assert(#sounds > 0)
        __psycoop_in_cutscene, __psycoop_cutscene_character = 1, 0
        playing = "" act("walk", 5) assert(playing == "") -- Raz is the one on screen
    )");
}

// In a scene Raz keeps his own jump sound and lines
void test_player_voice_in_scenes() {
    const std::string lua = all_helpers();
    const auto begin = lua.find("function __psycoop_hook_player_vocals");
    const auto end = lua.find("function __psycoop_set_local_char(", begin);
    const auto scene = lua.find("function __psycoop_in_live_scene");
    const auto scene_end = lua.find("function __psycoop_play_move_sfx", scene);
    PSY_CHECK(begin != std::string::npos && end != std::string::npos && scene != std::string::npos && scene_end != std::string::npos);
    run(R"(
        function strfind(text, part) return text == part .. "RA" and 1 or nil end
        function __psycoop_scene_playing() return __psycoop_in_cutscene or 0 end
        __psycoop_sfx_cache = {}
        function LoadSound(name) return name end
        local own, theirs = 0, 0
        function __psycoop_play_random_sfx() theirs = theirs + 1 end
        local raz = {rJumpSoundHandle = "hup"}
        function raz:onJumpSound() if self.rJumpSoundHandle == "hup" then own = own + 1 end end
        function raz:sayLine() own = own + 1 end
        Global = {player = raz}
        __psycoop_local_sfx_jump, __psycoop_local_sfx_hurt, __psycoop_level = "j", "h", "CAKC"
        )" + lua.substr(begin, end - begin) + lua.substr(scene, scene_end - scene) + R"(
        __psycoop_hook_player_vocals(0)
        local function both()
            own, theirs, __psycoop_local_sfx_cd = 0, 0, 0
            raz:onJumpSound() raz:sayLine("GLRA04RA")
            return own * 10 + theirs
        end
        assert(both() == 2)
        local muted = raz.rJumpSoundHandle
        assert(muted == "Silence")
        __psycoop_in_cutscene = 1
        assert(both() == 20 and raz.rJumpSoundHandle == muted)
        __psycoop_level = "STMU"
        assert(both() == 2)
        __psycoop_hook_player_vocals(1) -- Raz himself, anywhere
        assert(both() == 20 and raz.rJumpSoundHandle == "hup")
    )");
}

// The others on the menu's brain do the same moves as players in a game, without a sound
void test_quiet_on_the_brain() {
    const std::string lua = all_helpers();
    const auto begin = lua.find("function __psycoop_update_puppet");
    const auto end = lua.find("function __psycoop_despawn_puppet", begin);
    PSY_CHECK(begin != std::string::npos && end != std::string::npos);
    run(R"(
        local sounds = 0
        function __psycoop_play_random_sfx() sounds = sounds + 1 end
        __psycoop_play_action_sfx, __psycoop_play_sfx = __psycoop_play_random_sfx, __psycoop_play_random_sfx
        local function is(word) return function(a) return a == word and 1 or 0 end end
        __psycoop_is_hurt_anim, __psycoop_is_combat_or_psi_anim, __psycoop_is_jump_anim = is("hurt"), is("punch"), is("jump")
        __psycoop_is_land_anim, __psycoop_is_doublejump_anim = is("land"), is("twice")
        function __psycoop_ground_lift() return 0 end
        local moves = 0
        function __psycoop_sync_actor_fx() moves = moves + 1 end
        function GetPosition() return 0, 0, 0 end
        Global = {player = {}}
        for _, of in ipairs({"anims", "visual_scale", "seeker", "sfx_cd", "raz_rig", "was_jumping", "last_act_seq", "djump_seq",
                             "last_x", "last_y", "last_z", "names"}) do _G["__psycoop_puppet_" .. of] = {} end
        __psycoop_puppets = {{}}
        __psycoop_puppet_sfx_jump, __psycoop_puppet_sfx_djump, __psycoop_puppet_sfx_attack = {"j"}, {"d"}, {"a"}
        __psycoop_puppet_sfx_hurt, __psycoop_puppet_sfx_land = {"h"}, {"l"}
        )" + lua.substr(begin, end - begin) + R"(
        local function heard(level)
            __psycoop_level, sounds, moves = level, 0, 0
            for _, anim in ipairs({"jump", "land", "punch", "hurt", "twice"}) do
                for i = 1, 20 do __psycoop_update_puppet(1, 100, 0, 0, 0, 0, 0, anim, 0) end
            end
            assert(moves == 100)
            return sounds
        end
        assert(heard("CAMA") >= 5)
        assert(heard("STMU") == 0)
    )");
}

void test_babble_speaker() {
    const std::string lua = all_helpers();
    const auto begin = lua.find("function __psycoop_play_handle(");
    const auto end = lua.find("function __psycoop_play_sfx(", begin);
    PSY_CHECK(begin != std::string::npos && end != std::string::npos && begin < end);
    run(R"(
        local local_avatar, remote_avatar = {}, {}
        local heard, fallback = 0, 0
        __psycoop_local_avatar = local_avatar
        __psycoop_puppets = {[3] = remote_avatar}
        function __psycoop_is_voice_cue(cue) return 1 end
        function PlaySoundWithBabble(cue, speaker, snd)
            assert(cue == "ASAA001PL" and snd == 11)
            assert(speaker == (heard == 0 and local_avatar or remote_avatar))
            heard = heard + 1
            return 22
        end
        function PlaySound() fallback = fallback + 1 return 33 end
    )" + lua.substr(begin, end - begin) + R"(
        assert(__psycoop_play_handle("ASAA001PL", 11, 1) == 1)
        __psycoop_last_sfx_cue = nil
        assert(__psycoop_play_handle("ASAA001PL", 11, 0, 3) == 1)
        assert(heard == 2 and fallback == 0)
        PlaySoundWithBabble = nil
        __psycoop_last_sfx_cue = nil
        assert(__psycoop_play_handle("ASAA001PL", 11, 0, 3) == 1 and fallback == 1)
        __psycoop_level_age = 10
        __psycoop_last_sfx_age = 10
        __psycoop_last_sfx_cue = "ASAA001PL"
        assert(__psycoop_play_handle("ASAA001PL", 11, 0, 3) == 0)
        __psycoop_preview_request = 1
        assert(__psycoop_play_handle("ASAA001PL", 11, 1) == 1 and fallback == 2)
        assert(__psycoop_preview_snd == 11 and __psycoop_preview_inst == 33)
    )");
}

void test_dialogue_cue_detection() {
    const std::string lua = all_helpers();
    const auto begin = lua.find("function __psycoop_is_voice_cue(cue)");
    const auto end = lua.find("function __psycoop_stop_preview_voice()", begin);
    PSY_CHECK(begin != std::string::npos && end != std::string::npos && begin < end);
    run(R"(
        strfind = function(text, pattern, start, plain)
            if pattern == "^%u%u%u%u%d%d%d%u%u$" and text == "ASAA001PL" then return 1 end
            return nil
        end
        strsub = function(s, a, b) return "up" end
        strlen = function(s) return #s end
        strlower = function(s) return s end
    )" + lua.substr(begin, end - begin) + R"(
        assert(__psycoop_is_voice_cue("ASAA001PL") == 1)
        assert(__psycoop_is_voice_cue("MenuPopup") == 0)
    )");
}

void test_preview_voice_stop() {
    const std::string lua = all_helpers();
    const auto begin = lua.find("function __psycoop_stop_preview_voice()");
    const auto end = lua.find("function __psycoop_is_priority_voice_active()", begin);
    PSY_CHECK(begin != std::string::npos && end != std::string::npos && begin < end);
    run(R"(
        local stopped = 0
        function StopSoundInstance(snd, inst)
            assert(snd == 11 and inst == 22)
            stopped = stopped + 1
        end
        __psycoop_preview_snd = 11
        __psycoop_preview_inst = 22
        __psycoop_priority_voice_snd = 11
        __psycoop_priority_voice_inst = 22
        __psycoop_priority_voice_ticks = 240
    )" + lua.substr(begin, end - begin) + R"(
        __psycoop_stop_preview_voice()
        assert(stopped == 1 and __psycoop_priority_voice_inst == nil and __psycoop_priority_voice_ticks == 0)
        __psycoop_stop_preview_voice()
        assert(stopped == 1)
    )");
}

void test_preview_gestures() {
    bool replaced_point = false;
    int matched_dialogue = 0;
    for (const auto& c : CharacterRegistry::builtins()) {
        const int slot = CharacterRegistry::select_preview_dialogue_slot(c);
        if (slot >= 0) {
            ++matched_dialogue;
            const auto voice = CharacterRegistry::select_emote_voice(c, slot);
            const auto anim = CharacterRegistry::select_emote_anim(c, slot);
            PSY_CHECK(voice.cue.size() == 9 && !anim.empty() && anim.find("point") == std::string::npos);
        }
        const auto wave = CharacterRegistry::select_emote_anim(c, 0);
        const auto preview = CharacterRegistry::select_preview_anim(c);
        PSY_CHECK(!preview.empty());
        if (wave.find("point") != std::string::npos && preview.find("point") == std::string::npos) replaced_point = true;
    }
    PSY_CHECK(replaced_point && matched_dialogue > 0);
}

void test_priority_voice_replacement() {
    const std::string lua = kSharedLuaHelperChunk1;
    const auto begin = lua.find("function __psycoop_play_handle");
    const auto end = lua.find("function __psycoop_play_sfx", begin);
    PSY_CHECK(begin != std::string::npos && end != std::string::npos);
    run(R"(
        function __psycoop_is_voice_cue() return 1 end
        local stopped, count = {}, 0
        function PlaySound(_, sound) count = count + 1; return 100 + count end
        function StopSoundInstance(sound, instance) stopped[#stopped + 1] = {sound, instance} end
        __psycoop_level_age = 10
    )" + lua.substr(begin, end - begin) + R"(
        assert(__psycoop_play_handle("first", 11, 1) == 1)
        assert(#stopped == 0)
        __psycoop_level_age = 30
        assert(__psycoop_play_handle("second", 22, 1) == 1)
        assert(#stopped == 1 and stopped[1][1] == 11 and stopped[1][2] == 101)
        assert(__psycoop_priority_voice_snd == 22 and __psycoop_priority_voice_inst == 102)
    )");
}

void test_sizes() {
    using C = CharacterId;
    for (const C id : {C::ElOdio, C::ElCobra, C::ElTiger, C::ElDragon, C::ElEagle, C::Jasper, C::Phantom,
                       C::KnifeThrower, C::HeartyKnight, C::Lampita, C::BulldogPainter, C::CampBear, C::Linda,
                       C::Edgar, C::ColliePainter, C::DalmatianPainter, C::StBernardPainter, C::PigtailDancer,
                       C::AfroDancer, C::ConeDancer, C::TopHatDancer}) {
        PSY_CHECK(CharacterRegistry::find_by_id(id).visual_scale <= 0.75f);
    }
    for (const auto& c : CharacterRegistry::builtins()) {
        PSY_CHECK(c.visual_scale > 0.1f && c.visual_scale <= 6.0f);
        // These only ever sit at a table in Waterloo World, which put them in the floor
        for (const auto* anim : {&c.npc_idle_anim, &c.npc_move_anim, &c.npc_jump_anim, &c.npc_action_anim, &c.npc_hurt_anim, &c.npc_emote_anim})
            PSY_CHECK(anim->find("fred_wwidle") == std::string::npos && anim->find("fred_bonaparte/talkdown") == std::string::npos);
    }
}

void test_radio_start_failures() {
    const std::string start = radio_start_script(1);
    run(R"(
        function LoadSound(cue) return 0 end
        function PlaySound(a, s, c) return 22 end
    )" + start + R"(
        assert(__psycoop_radio_failed == 1 and __psycoop_radio_inst == nil)
        function LoadSound(cue) return 11 end
        function PlaySound(a, s, c) return -1 end
    )" + start + R"(
        assert(__psycoop_radio_failed == 1 and __psycoop_radio_inst == nil)
        function PlaySound(a, s, c) return 22 end
    )" + start + R"(
        assert(__psycoop_radio_failed == nil and __psycoop_radio_snd == 11 and __psycoop_radio_inst == 22)
        LoadSound = nil
    )" + start + R"(
        assert(__psycoop_radio_failed == 1 and __psycoop_radio_inst == nil)
    )");
}

} // namespace

int main() {
    test_radio_start_failures();
    test_scale_and_lift();
    test_labels_over_heads();
    test_both_kinds_are_raised();
    test_visible_in_scenes();
    test_who_hid_the_player();
    test_quiet_in_scenes();
    test_player_voice_in_scenes();
    test_quiet_on_the_brain();
    test_priority_voice_replacement();
    test_sizes();
    test_preview_gestures();
    test_preview_voice_stop();
    test_dialogue_cue_detection();
    test_babble_speaker();
    std::cout << "test_character_fit: ok\n";
}
