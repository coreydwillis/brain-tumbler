-- name: Party Announcer & Quick Modifiers
-- description: Built-in Lua 5.4 Mod API v2 showcase adding /lowg, /bighead, /hype, and round win-streak announcements

local streak_winner = ""
local streak_count = 0

local function on_round_end(winner)
    local w = winner or ""
    if w == "" or w == "DONE" then return end
    if w == streak_winner then
        streak_count = streak_count + 1
    else
        streak_winner = w
        streak_count = 1
    end
    if network_is_server() and streak_count >= 2 then
        psy_play_sound("RankUpPsi")
        psy_chat_broadcast("WIN STREAK! " .. streak_winner .. " has won " .. tostring(streak_count) .. " rounds in a row!")
    end
end

local function on_lowg_command(_arg)
    if not network_is_server() then
        psy_chat_local("Only the Host can toggle Moon Gravity via /lowg.")
        return true
    end
    local cur = psy_get_gravity()
    if cur <= 60 then
        psy_set_gravity(100)
        psy_chat_broadcast("Party Mod: Gravity restored to Normal (100%)!")
    else
        psy_set_gravity(50)
        psy_play_sound("GoalAppear")
        psy_chat_broadcast("Party Mod: Moon Gravity ON (50%)!")
    end
    return true
end

local function on_bighead_command(_arg)
    if not network_is_server() then
        psy_chat_local("Only the Host can toggle Giant Mode via /bighead.")
        return true
    end
    local cur = psy_get_scale()
    if cur >= 140 then
        psy_set_scale(100)
        psy_chat_broadcast("Party Mod: Character Scale restored to Normal (100%)!")
    else
        psy_set_scale(165)
        psy_play_sound("GoalAppear")
        psy_chat_broadcast("Party Mod: Giant Mode ON (165%)!")
    end
    return true
end

local function on_hype_command(_arg)
    if not network_is_server() then
        psy_chat_local("Only the Host can launch a hype countdown via /hype.")
        return true
    end
    psy_start_countdown(3)
    psy_chat_broadcast("GET READY! (" .. tostring(psy_gamemode_count()) .. " modes, " .. tostring(psy_character_count()) .. " characters)")
    return true
end

hook_event(HOOK_ON_ROUND_END, on_round_end)
hook_chat_command("lowg", "Toggle 50% Moon Gravity via Lua 5.4 Mod API v2 (Host)", on_lowg_command)
hook_chat_command("bighead", "Toggle 165% Giant Mode via Lua 5.4 Mod API v2 (Host)", on_bighead_command)
hook_chat_command("hype", "Start a 3-2-1-GO! hype countdown (Host)", on_hype_command)
