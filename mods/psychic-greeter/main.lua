-- name: Psychic Greeter & Dice Roller
-- description: Example psycoopdx Lua 5.4 community mod adding /roll, /where, and welcome greetings

local seed_step = 0

local function on_player_connected(playerIndex)
    if not network_is_server() then
        return
    end
    local p = gNetworkPlayers[playerIndex]
    if p and p.connected and playerIndex ~= network_local_index() then
        psy_chat_broadcast("Welcome to Whispering Rock, " .. p.name .. "!")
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
            table.insert(parts, p.name .. "@" .. lvl)
        end
    end
    psy_chat_local("Players: " .. table.concat(parts, ", "))
    return true
end

hook_event(HOOK_ON_PLAYER_CONNECTED, on_player_connected)
hook_chat_command("roll", "Roll a psychic die (usage: /roll [sides])", on_roll_command)
hook_chat_command("where", "Show every connected player's current Mental World", on_where_command)
