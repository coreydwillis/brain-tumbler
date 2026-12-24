-- name: Psychic Greeter & Camp Compass
-- description: Built-in multiplayer Lua 5.4 mod adding /roll, /where (friendly world names), /gg, and round cheers

local seed_step = 0
local last_winner = ""

local function on_player_connected(playerIndex)
    if not network_is_server() then
        return
    end
    local p = gNetworkPlayers[playerIndex]
    if p and p.connected and playerIndex ~= network_local_index() then
        psy_chat_broadcast("Welcome to Whispering Rock, " .. p.name .. "!")
    end
end

local function on_round_end(winner)
    last_winner = winner or ""
    if last_winner ~= "" then
        psy_chat_local("Round finished! Type /gg to cheer for " .. last_winner .. "!")
    end
end

local function on_roll_command(arg)
    local sides = tonumber(arg) or 20
    if sides < 2 then sides = 2 end
    if sides > 1000 then sides = 1000 end
    seed_step = seed_step + 1
    local me = gNetworkPlayers[network_local_index()]
    local val = ((math.floor(math.abs((me.x or 0) + (me.z or 0))) + seed_step * 7) % sides) + 1
    psy_play_sound("PsiCard")
    psy_chat_broadcast(me.name .. " rolled " .. tostring(val) .. " / " .. tostring(sides) .. "!")
    return true
end

local function on_where_command(_arg)
    local parts = {}
    for i = 0, 15 do
        local p = gNetworkPlayers[i]
        if p and p.connected then
            local lvl = (p.level and p.level ~= "") and p.level or "MENU"
            local label = psy_get_world_name and psy_get_world_name(lvl) or lvl
            table.insert(parts, p.name .. " @ " .. label)
        end
    end
    psy_chat_local("Players: " .. table.concat(parts, " | "))
    return true
end

local function on_gg_command(_arg)
    psy_play_sound("RankUpPsi")
    if last_winner ~= "" then
        psy_chat_broadcast("GG! Great round, " .. last_winner .. "!")
    else
        psy_chat_broadcast("GG everyone!")
    end
    return true
end

hook_event(HOOK_ON_PLAYER_CONNECTED, on_player_connected)
hook_event(HOOK_ON_ROUND_END, on_round_end)
hook_chat_command("roll", "Roll a psychic die (usage: /roll [sides])", on_roll_command)
hook_chat_command("where", "Show every connected player's friendly Mental World name", on_where_command)
hook_chat_command("gg", "Celebrate a great round in chat with a psychic chime", on_gg_command)
