#pragma once

// The game's side of first person, and of Web Busters' cobwebs. Two chunks of the Lua bridge: the rules
// for them are in docs/developer-guide.md. src/adapter/first_person.h decides when they run.

namespace psycoop {

// First person is a switch of its own, so any mode can use it. The view is a script camera in a camera
// slot the game isn't using, set again every frame. The game steers by whichever camera is on, so
// forward is where you look without any help. The level keeps its own camera in its own slot.
constexpr const char* kFirstPersonLua = R"lua(
    if __psycoop_fp_on == nil then __psycoop_fp_on = 0 end
    __psycoop_fp_cam = nil
    __psycoop_fp_x = 0
    __psycoop_fp_y = 0
    __psycoop_fp_z = 0
    __psycoop_fp_dust = 0

    function __psycoop_fp_busy()
        local p = Global and Global.player
        if not p or (IsDead and IsDead(p) == 1) then return 1 end
        if __psycoop_in_cutscene == 1 or (__psycoop_spectating or 0) == 1 then return 1 end
        if Global.levelScript and Global.levelScript.cutscenePlaying == 1 then return 1 end
        if not (GetCurrentCamera and SetCurrentCamera and SetCamera and SetCameraPosition and SetCameraOrientation and GetPosition) then
            return 1
        end
        return 0
    end

    -- How high the eyes are. Taken once, from the head of whoever this player looks like, so that walking
    -- and jumping animations don't shake the view.
    function __psycoop_fp_measure(p)
        local eye = 112
        local a = __psycoop_local_avatar
        if a and (not IsDead or IsDead(a) ~= 1) and GetBoneID and GetBoneWorldPosition then
            local id = GetBoneID(a, "headJA_1")
            if id and id >= 0 then
                local px, py, pz = GetPosition(p)
                local bx, by, bz = GetBoneWorldPosition(a, "headJA_1")
                if by and py then eye = by - py + 8 end
            end
        else
            eye = eye * (__psycoop_player_scale_pct or 100) / 100
        end
        if eye < 45 then eye = 45 elseif eye > 230 then eye = 230 end
        return eye
    end

    function __psycoop_fp_prop(key, mesh, anim)
        local ent = __psycoop_fp_props[key]
        if ent and (not IsDead or IsDead(ent) ~= 1) then return ent end
        if not __psycoop_spawn_fx_prop then return nil end
        ent = __psycoop_spawn_fx_prop("PsyCoopFp" .. key, mesh)
        __psycoop_fp_props[key] = ent
        if ent and anim and LoadAnim then LoadAnim(ent, anim, 0.04, 1) end
        return ent
    end
    __psycoop_fp_props = {}

    function __psycoop_fp_show_self(on)
        local p = Global and Global.player
        if not p or (IsDead and IsDead(p) == 1) then return end
        if __psycoop_local_avatar then
            __psycoop_set_ent_visible(__psycoop_local_avatar, on)
        else
            __psycoop_set_ent_visible(p, on)
            if SetEntityFlag and ENTITY_ALWAYS_POSE then SetEntityFlag(p, ENTITY_ALWAYS_POSE, 1) end
        end
    end

    -- Everyone starts in nearly the same place. Another player isn't drawn while your eyes are inside them.
    __psycoop_fp_near = {}
    function __psycoop_fp_hide_near(x, y, z)
        local id, ent = next(__psycoop_puppets or {}, nil)
        while id ~= nil do
            if not IsDead or IsDead(ent) ~= 1 then
                local hide = 0
                if x then
                    local ax, ay, az = GetPosition(ent)
                    if ax and (ax - x) * (ax - x) + (az - z) * (az - z) < 6400 and ay - y < 60 and y - ay < 220 then hide = 1 end
                end
                if hide == 1 then
                    __psycoop_fp_near[id] = 1
                    __psycoop_set_ent_visible(ent, 0)
                elseif __psycoop_fp_near[id] == 1 then
                    __psycoop_fp_near[id] = nil
                    __psycoop_set_ent_visible(ent, 1)
                end
            end
            id, ent = next(__psycoop_puppets, id)
        end
    end

    -- Back to the game's own view
    function __psycoop_fp_off()
        __psycoop_fp_on = 0
        __psycoop_fp_dust = 0
        local cam = __psycoop_fp_cam
        if not cam then return end
        __psycoop_fp_cam = nil
        SetCurrentCamera(cam.prev)
        local k, ent = next(__psycoop_fp_props, nil)
        while k ~= nil do
            __psycoop_safe_kill(ent)
            k, ent = next(__psycoop_fp_props, k)
        end
        __psycoop_fp_props = {}
        __psycoop_fp_hide_near(nil)
        if (__psycoop_spectating or 0) ~= 1 then __psycoop_fp_show_self(1) end
        -- The level tried to change its camera in the meantime. That went to our slot, so do it again now.
        local ctl = Global and Global.levelScript and Global.levelScript.camControl
        if cam.lost == 1 and __psycoop_in_cutscene ~= 1 and type(ctl) == "table" and ctl.setCamToTop then
            ctl:setCamToTop(nil, 1)
        end
    end

    -- Every frame while it's on. yaw, pitch and fov are the camera's. f, r and u are its forward, right and up.
    -- dust is 1 while the button is held, and reach is how far away the web in the crosshair is, or 0.
    function __psycoop_fp_frame(yaw, pitch, fov, fx, fy, fz, rx, rz, ux, uy, uz, dust, reach, fill)
        if __psycoop_fp_busy() == 1 then
            __psycoop_fp_off()
            return
        end
        local p = Global.player
        local px, py, pz = GetPosition(p)
        if not px then return end
        local cam = __psycoop_fp_cam
        if not cam then
            local prev = GetCurrentCamera()
            if not prev then return end
            cam = {prev = prev, slot = (prev == 2) and 3 or 2, eye = __psycoop_fp_measure(p), lost = 0}
            __psycoop_fp_cam = cam
            SetCurrentCamera(cam.slot)
            SetCamera(1, 1)
        end
        local now = GetCurrentCamera()
        if now ~= cam.slot then
            cam.prev = now
            cam.lost = 1
            SetCurrentCamera(cam.slot)
        end
        if GetCamera and GetCamera() ~= 1 then
            cam.lost = 1
            SetCamera(1, 1)
        end
        local ex, ey, ez = px, py + cam.eye, pz
        SetCameraOrientation(pitch, yaw, 0)
        SetCameraPosition(ex, ey, ez)
        if SetCameraFieldOfView then SetCameraFieldOfView(fov, 0, 0, 0) end
        __psycoop_fp_x, __psycoop_fp_y, __psycoop_fp_z = ex, ey, ez
        __psycoop_fp_on = 1
        __psycoop_fp_dust = dust
        __psycoop_fp_show_self(0)
        __psycoop_fp_hide_near(ex, ey, ez)
        if IsRazZLocked and BreakZLock and IsRazZLocked() == 1 then BreakZLock() end

        -- The body goes the way it moves, at once: the game stops a runner who has to turn round. Standing
        -- still, it faces where you look. Ladders, rails and the like place the body themselves.
        if __psycoop_atan2_deg and GetControlHandler and kCONTROL_PLAYER and GetControlHandler() == kCONTROL_PLAYER then
            local mx, my, mz = 0, 0, 0
            if GetPlayerControlCameraRelativeVector then mx, my, mz = GetPlayerControlCameraRelativeVector() end
            if not mx or not mz or mx * mx + mz * mz < 0.01 then
                -- Level, however far up or down you look
                mx, mz = rz, -rx
            end
            local ox, oy, oz = GetOrientation(p)
            SetOrientation(p, ox or 0, __psycoop_atan2_deg(mx, mz), oz or 0)
        end
        __psycoop_fp_duster(ex, ey, ez, yaw, pitch, fx, fy, fz, rx, rz, ux, uy, uz, dust, reach, fill)
    end

    -- The Cobweb Duster in your hand, and its hose reaching for the web
    function __psycoop_fp_duster(ex, ey, ez, yaw, pitch, fx, fy, fz, rx, rz, ux, uy, uz, dust, reach, fill)
        local body = __psycoop_fp_prop("Duster", "GlobalModels/Objects/HeldObjects/Duster.plb", nil)
        local tip = __psycoop_fp_prop("Tip", "GlobalModels/Objects/HeldObjects/Duster_Spinners.plb", "anims/objects/duster/Duster_spinner_SpinCycle.jan")
        if not body or not tip then return end
        -- Its nozzle points down when it's held by the handle, so it's tipped forward by a quarter turn
        local ahead, side, low = 52, 26, 34
        local turn = yaw + 180
        if turn >= 360 then turn = turn - 360 end
        local tilt = -90 - pitch
        local bx, by, bz = ex + fx * ahead + rx * side - ux * low, ey + fy * ahead - uy * low, ez + fz * ahead + rz * side - uz * low
        SetPosition(body, bx, by, bz)
        SetOrientation(body, tilt, turn, 0)
        __psycoop_set_ent_visible(body, 1)
        local tx, ty, tz = bx + fx * 23.5 + ux * 16, by + fy * 23.5 + uy * 16, bz + fz * 23.5 + uz * 16
        if dust == 1 then
            local out = 140
            if reach > 0 then out = 60 + (reach - 60) * (0.35 + 0.65 * fill) end
            local gx, gy, gz = ex + fx * out, ey + fy * out, ez + fz * out
            if RenderSpline and LoadTexture then
                if not __psycoop_fp_hose then __psycoop_fp_hose = LoadTexture("Textures/woodplank.tga") end
                local pts = {}
                local i = 0
                while i <= 5 do
                    local t = i / 5
                    pts[i] = {xpos = tx + (gx - tx) * t, ypos = ty + (gy - ty) * t, zpos = tz + (gz - tz) * t}
                    i = i + 1
                end
                if __psycoop_fp_hose then RenderSpline(__psycoop_fp_hose, 3, 0.02, 4, pts) end
            end
            tx, ty, tz = gx, gy, gz
        end
        SetPosition(tip, tx, ty, tz)
        SetOrientation(tip, tilt, turn, 0)
        __psycoop_set_ent_visible(tip, 1)
    end
)lua";

// Web Busters' cobwebs. They're props of the mod's own with the cobweb's model, so taking one never
// reaches the game's count of webs or the save. The level's own webs are hidden for the round, and the
// props stand in the same places.
constexpr const char* kWebBustersLua = R"lua(
    __psycoop_wb_list = {}          -- by spot: x, y, z, rx, ry, rz, ent, up, gone
    __psycoop_webs_n = 0
    __psycoop_webs_own = nil     -- the level's webs that are hidden

    -- Is this one of the level's own cobwebs, still there to take?
    function __psycoop_web_is_own(ent)
        if strlower(ent.Type or "") == "global.collectibles.cobweb" and ent.taken ~= 1 then return 1 end
        return 0
    end

    -- Every entity of the level, one at a time. ForEachEntityInRadius only knows the part the player is in.
    function __psycoop_web_each(cb)
        if foreach_entity then
            foreach_entity(cb, 1)
        elseif ForEachEntityInRadius and Global and Global.player then
            local px, py, pz = GetPosition(Global.player)
            if px then ForEachEntityInRadius(px, py, pz, 24000, cb) end
        end
    end

    function __psycoop_web_scan_cb(ent)
        if not ent or type(ent) ~= "table" then return end
        if IsDead and IsDead(ent) == 1 then return end
        local n = strlower(ent.Name or "")
        local t = strlower(ent.Type or "")
        if strfind(n, "psycoop", 1, 1) then return end
        local own = __psycoop_web_is_own(ent)
        if own ~= 1 then
            if __psycoop_web_near[t] ~= 1 then return end
            if ent.taken == 1 or ent.collected == 1 then return end
        end
        local x, y, z = GetPosition(ent)
        if not x or x * x + y * y + z * z < 10 or getn(__psycoop_web_found) >= 400 then return end
        local dx, dy, dz = x - __psycoop_web_px, y - __psycoop_web_py, z - __psycoop_web_pz
        local c = {x = x, y = y, z = z, rx = -999, ry = 0, rz = 0, own = own, far = sqrt(dx * dx + dy * dy + dz * dz)}
        if own == 1 then
            local rx, ry, rz = GetOrientation(ent)
            c.rx, c.ry, c.rz = rx or 0, ry or 0, rz or 0
        else
            c.y = y + 30
        end
        tinsert(__psycoop_web_found, c)
    end
    -- What a web can stand by: things the level puts where players go
    __psycoop_web_near = {
        ["global.collectibles.figment"] = 1, ["global.collectibles.splinefigment"] = 1,
        ["global.collectibles.emotionalbaggage"] = 1, ["global.collectibles.emotionalbaggagetag"] = 1,
        ["global.collectibles.maxammoup"] = 1, ["global.collectibles.maxconfusionup"] = 1,
        ["global.collectibles.maxlivesup"] = 1, ["global.collectibles.oneup"] = 1
    }

    -- Finds up to 30 places for webs, not far from here and spread out: the level's own first, then by its
    -- collectibles, which players can always get to. The answer is in __psycoop_web_count and
    -- __psycoop_web_v0_0 on, six numbers for each.
    function __psycoop_web_scan()
        __psycoop_web_count = 0
        if (__psycoop_level_age or 0) < 24 or not Global or not Global.player then return end
        local px, py, pz = GetPosition(Global.player)
        if not px then return end
        __psycoop_web_found = {}
        __psycoop_web_px, __psycoop_web_py, __psycoop_web_pz = px, py, pz
        __psycoop_web_each(__psycoop_web_scan_cb)
        local found = __psycoop_web_found
        sort(found, function(a, b) return a.far < b.far end)
        local total = getn(found)
        local picked = {}
        local n = 0
        local reach = 6000
        while reach <= 48000 and n < 16 do
            local gap = 1200
            while gap >= 350 and n < 30 do
                local own = 1
                while own >= 0 do
                    local i = 1
                    while i <= total and n < 30 and found[i].far <= reach do
                        local c = found[i]
                        if c.own == own and not c.used then
                            local room = gap
                            if own == 1 then room = 150 end
                            local ok = 1
                            local j = 1
                            while j <= n do
                                local o = picked[j]
                                local dx, dy, dz = c.x - o.x, c.y - o.y, c.z - o.z
                                if dx * dx + dy * dy + dz * dz < room * room then
                                    ok = 0
                                    break
                                end
                                j = j + 1
                            end
                            if ok == 1 then
                                n = n + 1
                                picked[n] = c
                                c.used = 1
                            end
                        end
                        i = i + 1
                    end
                    own = own - 1
                end
                gap = gap * 0.6
            end
            reach = reach * 2
        end
        local i = 1
        while i <= n do
            local c = picked[i]
            local at = "__psycoop_web_v" .. (i - 1) .. "_"
            setglobal(at .. 0, c.x)
            setglobal(at .. 1, c.y)
            setglobal(at .. 2, c.z)
            setglobal(at .. 3, c.rx)
            setglobal(at .. 4, c.ry)
            setglobal(at .. 5, c.rz)
            i = i + 1
        end
        __psycoop_web_found = nil
        __psycoop_web_count = n
    end

    function __psycoop_web_own_cb(ent)
        if not ent or type(ent) ~= "table" or (IsDead and IsDead(ent) == 1) then return end
        if __psycoop_web_is_own(ent) ~= 1 or strfind(ent.Name or "", "PsyCoop", 1, 1) then return end
        __psycoop_webs_own[ent.Name or ""] = ent
    end

    function __psycoop_webs_hide_own()
        if not __psycoop_webs_own then
            __psycoop_webs_own = {}
            __psycoop_web_each(__psycoop_web_own_cb)
        end
        local k, ent = next(__psycoop_webs_own, nil)
        while k ~= nil do
            if not IsDead or IsDead(ent) ~= 1 then
                __psycoop_set_ent_visible(ent, 0)
                if SetPhysicsFlag and PHYSICS_COLLIDEE then SetPhysicsFlag(ent, PHYSICS_COLLIDEE, 0) end
                if ent.setEntityInterestLevel then ent:setEntityInterestLevel(0) end
                if ent.setFXOff and ent.bFXOn == 1 then ent:setFXOff() end
            end
            k, ent = next(__psycoop_webs_own, k)
        end
    end

    -- Everything back as it was
    function __psycoop_webs_clear()
        local i = 0
        while i < __psycoop_webs_n do
            if __psycoop_wb_list[i] then __psycoop_safe_kill(__psycoop_wb_list[i].ent) end
            i = i + 1
        end
        __psycoop_wb_list = {}
        __psycoop_webs_n = 0
        if not __psycoop_webs_own then return end
        local k, ent = next(__psycoop_webs_own, nil)
        while k ~= nil do
            if not IsDead or IsDead(ent) ~= 1 then
                __psycoop_set_ent_visible(ent, 1)
                if SetPhysicsFlag and PHYSICS_COLLIDEE then SetPhysicsFlag(ent, PHYSICS_COLLIDEE, 1) end
                if ent.setEntityInterestLevel and kCOBWEB_INTEREST then ent:setEntityInterestLevel(kCOBWEB_INTEREST) end
                if ent.setFXOn then ent:setFXOn() end
            end
            k, ent = next(__psycoop_webs_own, k)
        end
        __psycoop_webs_own = nil
    end

    function __psycoop_webs_spot(i, x, y, z, rx, ry, rz)
        if __psycoop_wb_list[i] then __psycoop_safe_kill(__psycoop_wb_list[i].ent) end
        __psycoop_wb_list[i] = {x = x, y = y, z = z, rx = rx, ry = ry, rz = rz, up = 0, size = 1}
        -- The level's own can be as big as a wall. The others hang in the open, where that's in the way.
        if rx == -999 then __psycoop_wb_list[i].size = 0.5 end
        if i >= __psycoop_webs_n then __psycoop_webs_n = i + 1 end
    end

    -- up lists the spots that have a web, as ",0,4,"
    function __psycoop_webs_set(up)
        __psycoop_webs_hide_own()
        local i = 0
        while i < __psycoop_webs_n do
            local w = __psycoop_wb_list[i]
            if w then
                local on = strfind(up, "," .. i .. ",", 1, 1) and 1 or 0
                if on ~= w.up then
                    w.up = on
                    w.gone = (on == 0) and GetGameTimeSecs() or nil
                end
            end
            i = i + 1
        end
    end

    -- Every frame. Makes one web at a time, so a new round doesn't stop the game for a moment.
    function __psycoop_webs_tick()
        local made = 0
        local now = GetGameTimeSecs()
        local ex, ey, ez = GetPosition(Global.player)
        local i = 0
        while i < __psycoop_webs_n do
            local w = __psycoop_wb_list[i]
            local ent = w and w.ent
            if ent and IsDead and IsDead(ent) == 1 then
                w.ent = nil
                ent = nil
            end
            if w and w.up == 1 and not ent and made == 0 then
                made = 1
                ent = __psycoop_spawn_fx_prop("PsyCoopWeb" .. i, "GlobalModels/CO_Collectibles/Co_Cobweb.plb")
                w.ent = ent
                if ent then
                    if SetBaseTexture then SetBaseTexture(ent, "Textures/Collectibles/Cobwebs/cobweb.dds") end
                    SetPosition(ent, w.x, w.y, w.z)
                    if w.rx ~= -999 then SetOrientation(ent, w.rx, w.ry, w.rz) end
                    if SetScale then SetScale(ent, w.size, w.size, w.size) end
                    __psycoop_set_ent_visible(ent, 1)
                end
            end
            if ent then
                if w.up == 1 then
                    -- One that isn't on a wall turns to whoever is looking, so it's never seen edge on. The model lies
                    -- flat, so it's stood up first.
                    if w.rx == -999 and ex and __psycoop_atan2_deg then
                        SetOrientation(ent, 90, __psycoop_atan2_deg(ex - w.x, ez - w.z), 0)
                    end
                else
                    local t = (now - (w.gone or 0)) / 0.25
                    if t >= 1 or t < 0 then
                        __psycoop_safe_kill(ent)
                        w.ent = nil
                    elseif SetScale then
                        local s = w.size * (1 - 0.9 * t)
                        SetScale(ent, s, s, s)
                    end
                end
            end
            i = i + 1
        end
    end
)lua";

} // namespace psycoop
