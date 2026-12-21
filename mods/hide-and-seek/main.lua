-- name: Sardines
-- description: Hide and seek in reverse. One player hides, and everyone who finds them hides too.

-- Everything here runs on the host. Players who join don't need this mod.
local HIDE_SECONDS = 20
local hidden = {}
local found = 0
local clock = 0

local function players()
    local list = {}
    for i = 0, 15 do
        if gNetworkPlayers[i].playing then list[#list + 1] = i end
    end
    return list
end

local function on_start()
    hidden, found, clock = {}, 0, 0
    local list = players()
    if #list == 0 then return end
    local first = list[math.random(#list)]
    hidden[first] = true
    psy_set_role(first, "it")
    psy_set_mode_text("HIDE! They start looking in " .. HIDE_SECONDS .. "s", first)
    psy_chat_broadcast(gNetworkPlayers[first].name .. " is hiding. Give them " .. HIDE_SECONDS .. " seconds!")
end

local function on_tick(dt)
    local before = clock
    clock = clock + dt
    if clock < HIDE_SECONDS then
        psy_set_mode_text("LOOK AWAY! " .. math.ceil(HIDE_SECONDS - clock) .. "s")
        return
    end
    if before < HIDE_SECONDS then
        psy_play_sound("GoalAppear")
        psy_chat_broadcast("Go and find them! Touch them to squeeze in.")
        for i in pairs(hidden) do psy_set_mode_text("STAY HIDDEN!", i) end
    end
    local looking, hiding = 0, 0
    for _, i in ipairs(players()) do
        if hidden[i] then hiding = hiding + 1 else looking = looking + 1 end
    end
    if hiding == 0 then      -- the only one hiding left the game
        psy_end_round("NO ONE")
        return
    end
    psy_set_mode_text("STILL LOOKING: " .. looking)
    if looking == 0 then psy_end_round() end
end

local function on_touch(finder, target)
    if clock < HIDE_SECONDS or hidden[finder] or not hidden[target] then return end
    hidden[finder] = true
    found = found + 1
    psy_add_score(finder, math.max(20, 120 - found * 20))
    psy_set_role(finder, "it")
    psy_set_mode_text("FOUND THEM! STAY HIDDEN!", finder)
    psy_chat_broadcast(gNetworkPlayers[finder].name .. " squeezed in!")
end

register_mode({
    id = "sardines",
    name = "Sardines",
    description = "One hides. Find them, then hide with them. First to find them scores most.",
    round_time = 240,
    min_players = 3,
    on_start = on_start,
    on_tick = on_tick,
    on_touch = on_touch,
})
