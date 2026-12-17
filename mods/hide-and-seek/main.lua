-- name: Hide and Seek
-- description: Psychonauts Hide and Seek gamemode (inspired by sm64coopdx/mods/hide-and-seek.lua)
-- incompatible: gamemode

local ROUND_STATE_WAIT = 0
local ROUND_STATE_HIDING = 1
local ROUND_STATE_ACTIVE = 2
local ROUND_STATE_END = 3

local HIDE_TIME_SECONDS = 30
local ROUND_TIME_SECONDS = 240

gGlobalSyncTable.roundState = ROUND_STATE_WAIT
gGlobalSyncTable.timer = 0
gGlobalSyncTable.arenaLevel = "CASA" -- Whispering Rock Campground

local function on_update()
    -- Host drives the round state machine
    if not network_is_server() then
        return
    end

    if gGlobalSyncTable.roundState == ROUND_STATE_HIDING then
        if gGlobalSyncTable.timer > 0 then
            gGlobalSyncTable.timer = gGlobalSyncTable.timer - 1
        else
            gGlobalSyncTable.roundState = ROUND_STATE_ACTIVE
            gGlobalSyncTable.timer = ROUND_TIME_SECONDS * 30
            psy_chat_broadcast("Seekers released! Ready or not, here they come!")
        end
    end
end

local function on_player_touch(attackerIndex, victimIndex)
    if gGlobalSyncTable.roundState ~= ROUND_STATE_ACTIVE then
        return
    end

    local attacker = gPlayerSyncTable[attackerIndex]
    local victim = gPlayerSyncTable[victimIndex]

    if attacker.isSeeker and not victim.isSeeker then
        victim.isSeeker = true
        psy_chat_broadcast(gNetworkPlayers[victimIndex].name .. " was found and is now a Seeker!")
    end
end

local function on_start_command(msg)
    if not network_is_server() then
        psy_chat_local("Only the lobby host can start a Hide & Seek round.")
        return true
    end

    gGlobalSyncTable.roundState = ROUND_STATE_HIDING
    gGlobalSyncTable.timer = HIDE_TIME_SECONDS * 30
    psy_chat_broadcast("Hide & Seek started! Hiders have " .. HIDE_TIME_SECONDS .. "s to hide!")
    return true
end

hook_event(HOOK_UPDATE, on_update)
hook_event(HOOK_ON_PLAYER_TOUCH, on_player_touch)
hook_chat_command("hidestart", "Start a Hide & Seek round", on_start_command)
