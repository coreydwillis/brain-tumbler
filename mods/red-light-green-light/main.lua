-- name: Red Light, Green Light
-- description: Run on green, freeze on red. Move on red and you're out.

local GRACE = 0.8        -- seconds to stop, so a slow connection isn't unfair
local STILL = 60         -- game units a player can slide on red (100 is a metre)
local red = false
local left = 0           -- seconds until the light changes
local since = 0          -- seconds since it last changed
local spot = {}          -- where each player last scored, or stood on red
local participants = {}  -- slot and name at the start of the round

local function each_player(fn)
    for i = 0, 15 do
        if participants[i] and psy_in_round(i) then fn(i, gNetworkPlayers[i]) end
    end
end

local function moved(i, p)
    local s = spot[i]
    if not s then return 0 end
    return math.sqrt((p.x - s.x) ^ 2 + (p.z - s.z) ^ 2)
end

local function remember(i, p)
    spot[i] = { x = p.x, z = p.z }
end

local function set_light(to_red)
    red = to_red
    left = red and (GRACE + 2 + math.random() * 2) or (3 + math.random() * 4)
    since = 0
    spot = {}
    psy_set_mode_text(red and "RED LIGHT: FREEZE!" or "GREEN LIGHT: RUN!")
    psy_play_sound(red and "AlertDefault" or "GoalAppear")
end

local function on_start()
    participants = {}
    for i = 0, 15 do
        local player = gNetworkPlayers[i]
        if player.playing then participants[i] = player.name end
    end
    set_light(false)
end

local function on_tick(dt)
    for i, name in pairs(participants) do
        local player = gNetworkPlayers[i]
        if not player.playing or player.name ~= name then participants[i] = nil end
    end
    left = left - dt
    since = since + dt
    if left <= 0 then
        set_light(not red)
        return
    end
    -- Only players who have finished loading the level are watched.
    each_player(function(i, p)
        if not spot[i] then
            if not red or since >= GRACE then remember(i, p) end
        elseif red then
            if moved(i, p) > STILL then
                psy_set_role(i, "out")
                psy_chat_broadcast(p.name .. " moved on red!")
            end
        elseif moved(i, p) >= 100 then
            psy_add_score(i, 1)      -- a point for every metre
            remember(i, p)
        end
    end)
    local standing, last = 0, nil
    for i in pairs(participants) do
        if not gPlayerSyncTable[i].isCaught then
            standing = standing + 1
            last = i
        end
    end
    if standing == 1 then
        psy_add_score(last, 100)
        psy_end_round(last)
    elseif standing == 0 then
        psy_end_round("NO ONE")
    end
end

register_mode({
    id = "red_light",
    name = "Red Light, Green Light",
    description = "Run on green for points, freeze on red. Last one standing wins.",
    round_time = 120,
    on_start = on_start,
    on_tick = on_tick,
})
