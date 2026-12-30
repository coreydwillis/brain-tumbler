-- The museum in the Main Lodge, for the launcher's Visit the Museum button and the door on the start
-- menu. See docs/museum.md. Lua 4.0, like shared/tweaks/tweaks.lua. psytweaks.h loads this after it.
-- Loading a level clears every Lua global, so this is loaded again in each level.

-- Each stand is one conversation. A page is one speech bubble, up to 170 letters, with no "/" in it.
-- They state confirmed facts only. The sources are in docs/museum.md.
PsyMuseumStands = {
  {name = "Versions", label = "Versions", model = "Quentin", x = 5520, z = -7780, facing = 60, pages = {
    "Psychonauts came out on Xbox, PC and PlayStation 2 in 2005.",
    "Patch 1.04, from October 2005, is the last official patch for the PC discs.",
    "The Steam update of September 29, 2011 added achievements, cloud saves and an easier Meat Circus.",
    "This museum is a fan project. It isn't made or endorsed by Double Fine."}},
  {name = "MeatCircus", label = "Meat Circus", model = "Phoebe", x = 6540, z = -8230, facing = 0, pages = {
    "The Steam update of September 29, 2011 made Meat Circus easier. Little Oly starts the escort with 60 health instead of 20.",
    "Knives fly at 2500 instead of 4000, and no longer knock Raz back.",
    "The father's second attack was taken out, and the rising water now stops at a set height."}},
  {name = "PS2Levels", label = "PS2 Test Levels", model = "Vernon", x = 7140, z = -8300, facing = 0, pages = {
    "The US PS2 disc still has 11 test levels and early maps that the PC game doesn't. ActionLand was a gym for testing how Raz moves.",
    "Combat Test has several fighting areas. Early Nightmares is the largest of the 11, and has scenery only.",
    "Gravity Cube has gravity on every side."}},
  {name = "Dec2004", label = "Xbox, December 2004", model = "Kitty", x = 7320, z = -7180, facing = 180, pages = {
    "This Xbox build is from December 17, 2004, four months before release. It has 30 level files.",
    "The asylum interior, the Milkman, Napoleon, Black Velvetopia, Gloria's Theater and Meat Circus aren't in it.",
    "It has scripts for a journal, and for a train, a biplane, a gunship and tanks in Lungfishopolis.",
    "Its PSI Challenge Markers have symbols on them."}},
  {name = "Feb2005", label = "Xbox, February 2005", model = "Milka", x = 6000, z = -6700, facing = 180, pages = {
    "This Xbox build is from February 14, 2005, two months before release. It has the same 50 level files as the finished game.",
    "It has files for two fruit carts in Black Velvetopia, a spy prison in Waterloo World, and a dowsing rod counter on the screen."}}}

-- Hidden up on the lodge's beams, in this order. One with a level is a way into it. To add, move or
-- take out a secret, change this list. PsyMuseumFindBeams picks the places.
PsyMuseumSecrets = {
  {name = "Climb", model = "Dogen", pages = {
    "You found one! The PC version's script for the burning climb in Meat Circus lists places for four more platforms.",
    "We haven't found anything that uses them."}},
  {name = "Cube", model = "Franke", level = "TEST_CUBEGRAVITY", title = "Gravity Cube"},
  {name = "Dances", model = "Quentin", pages = {
    "The Xbox build from December 2004 has three dances for Raz that aren't in the PC game's files.",
    "For Milla's mind, it has a ring slide, a petal platform and a bubble fan platform."}},
  {name = "Combat", model = "Kitty", level = "CMBT", title = "Combat Test"},
  {name = "Dark", model = "Vernon", pages = {
    "The files on the PS2 disc have no names. The game finds each one by a number worked out from its name.",
    "One of the 11 levels, Collision Test, has no lights at all. It's completely black."}},
  {name = "Nightmares", model = "Phoebe", level = "NILA", title = "Early Nightmares"}}

-- The highest and lowest beams worth looking at, and the part of the level that the lodge is in.
PsyMuseumRoom = {x1 = 4900, x2 = 8300, z1 = -9300, z2 = -5900, low = 300, high = 3000}

PsyMuseumRemove = {
  "Quentin", "Phoebe", "Vernon", "Dogen", "Franke", "Kitty", "Milka", "turntable", "drums",
  "FordShopController", "Spatula", "Ford", "DreamFluff", "PSIChallengeCore", "DowsingRod", "CobwebDuster",
  "PSIBallColor", "MentalMagnet", "CobwebDusterGrabber", "CobwebDusterFX", "BurgerSizzleSoundSource",
  "scavVoodooDollie"}

function PsyMuseumNothing()
end

-- Adds a character that calls use(self) when the player presses the Use button beside it. Raz can walk
-- through a thin one, so that it can't block a beam or the place where he arrives.
function PsyMuseumAdd(name, label, model, x, y, z, facing, prompt, use, thin)
  local idle, height = "campkids/breathe", 189
  if model == "Sheegor" then
    idle, height = "shegore/posea_breathe", 250
  end
  local size = " self.collSphereRadius=55"
  if thin then
    size = ""
  end
  local e = SpawnScript("Global.Props.Geometry", "PsyMuseum" .. name, "self.meshName='Characters/" .. model ..
    ".plb' self.idleAnimation='anims/" .. idle .. ".jan' self.bInteresting=1" .. size .. " self.height=150", 1)
  if not e then
    return
  end
  e:setPosition(x, y, z)
  e:setOrientation(0, facing, 0)
  e.proximityLine = prompt
  e.onItem = use
  e.stateTalk = PsyMuseumTalk
  if label then
    DisplayText3(label, x, y + height, z, 0, facing)
  end
  return e
end

-- Shows one page in the game's own speech bubble until the player goes on. Returns 1 to end the talk.
-- The game closes the bubble itself when the player presses Jump, or after a long wait.
function PsyMuseumPage(self, text)
  -- A new line is ignored while an old one is still closing.
  local tries = 0
  repeat
    self:sayLine(text, 0, 1, nil, 0)
    Yield()
    tries = tries + 1
  until IsSaylineDone(self) ~= 1 or tries >= 10
  while IsSaylineDone(self) ~= 1 do
    if self.PsyMuseumStop or GetPlayerDist(self) > 450 then
      RemoveSayline()
      return 1
    end
    if self.PsyMuseumNext then
      RemoveSayline()
      break
    end
    Yield()
  end
  Yield()
end

-- The state that a character is in during a talk. Each page follows the last without a new press on
-- the stand, and walking away ends it.
function PsyMuseumTalk(self)
  while PsyMuseumTalking do
    Yield()
  end
  PsyMuseumTalking = self
  local prompt, last = self.proximityLine, getn(self.PsyMuseumPages)
  self.PsyMuseumStop = nil
  for page = 1, last do
    self.PsyMuseumNext = nil
    self.proximityLine = "Go on"
    if page == last then
      self.proximityLine = "Finish"
    end
    if PsyMuseumPage(self, self.PsyMuseumPages[page]) then
      break
    end
  end
  self.proximityLine = prompt
  PsyMuseumTalking = nil
  self:setState(nil)
end

-- The Use button starts a talk. During one it shows the next page, as Jump does.
function PsyMuseumRead(self)
  if PsyMuseumTalking == self then
    self.PsyMuseumNext = 1
    return
  end
  if PsyMuseumTalking then
    PsyMuseumTalking.PsyMuseumStop = 1
  end
  self:setState("Talk")
end

-- A way into another level. It's shut until the levels from the player's disc are there.
function PsyMuseumDoor(name, label, model, x, y, z, facing, level, title, doors, thin)
  local e
  if doors then
    e = PsyMuseumAdd(name, label and "To " .. title, model, x, y, z, facing, "Go to " .. title, PsyMuseumGo, thin)
  else
    e = PsyMuseumAdd(name, label and title .. " (closed)", model, x, y, z, facing, "Look at the door", PsyMuseumRead, thin)
  end
  if e then
    e.PsyMuseumLevel = level
    e.PsyMuseumPages = {
      title .. " is behind this door.",
      "To open it, choose your PS2 disc image in Brain Tumbler, in Settings > Cut Content."}
  end
end

function PsyMuseumGo(self)
  PsyLauncherVisitMark(1)
  local game = Global.saved and Global.saved.Global
  if game then game.PsyMuseumExhibit = 1 end
  PsyMuseumExhibitFinished = nil
  PsyMuseumInExhibit = 1
  -- The native hook records the visit on its next tick before the level loads.
  PsyMuseumGoing, PsyMuseumGoingWait, PsyMuseumGoingStart = self, 5, 1
end

-- The game says nothing when it can't open a level.
function PsyMuseumCheckDoor()
  if PsyMuseumGoingStart then
    PsyMuseumGoingStart = nil
    LoadNewLevel(PsyMuseumGoing.PsyMuseumLevel)
    return
  end
  if PsyMuseumGoing then
    PsyMuseumGoingWait = PsyMuseumGoingWait - 1
    if PsyMuseumGoingWait <= 0 then
      if PsyMuseumGoing.PsyMuseumLevel == "MUSGALLERY" then
        PsyMuseumGoing.PsyMuseumPages = {"The gallery didn't open. Check the prototype gallery in Brain Tumbler, in Settings > Cut Content."}
      else
        PsyMuseumGoing.PsyMuseumPages = {"This level didn't open. Choose your PS2 disc image again in Brain Tumbler, in Settings > Cut Content."}
      end
      PsyMuseumRead(PsyMuseumGoing)
      local game = Global.saved and Global.saved.Global
      if game then game.PsyMuseumExhibit = nil end
      PsyMuseumInExhibit = nil
      PsyMuseumExhibitFinished = 1
      PsyMuseumGoing = nil
    end
  end
end

-- What a straight line from one point to another touches first: 1 or nil, its height, and how level it is.
function PsyMuseumTouch(x1, y1, z1, x2, y2, z2)
  local hit, x, y, z, nx, ny = CheckForCollision(x1, y1, z1, x2, y2, z2, 0, 0, Global.player)
  if hit == 1 then
    return 1, y, ny
  end
end

-- The height of a beam's top at x, z, or nil. A beam is thin, has air under it, room for Raz on it and
-- a roof over it.
function PsyMuseumBeamAt(x, z)
  local room = PsyMuseumRoom
  local hit, under = PsyMuseumTouch(x, room.low - 50, z, x, room.high, z)
  if not hit or under < room.low then
    return
  end
  local top, level
  hit, top, level = PsyMuseumTouch(x, under + 200, z, x, under + 4, z)
  if not hit or level < 0.9 then
    return
  end
  local roof
  hit, roof = PsyMuseumTouch(x, top + 5, z, x, top + 3000, z)
  if hit and roof - top >= 200 and PsyMuseumTouch(x, room.low - 50, z, x, -100, z) then
    return top
  end
end

-- 1 when nothing is between a place up high and the air over one of the stands, so it's inside the room.
function PsyMuseumInside(x, y, z)
  for i = 1, getn(PsyMuseumStands) do
    local s = PsyMuseumStands[i]
    if not PsyMuseumTouch(s.x, y + 60, s.z, x, y + 60, z) then
      return 1
    end
  end
end

-- How far a beam goes on from x, z in one direction, up to 60.
function PsyMuseumReach(x, y, z, dx, dz)
  local far = 0
  for step = 10, 60, 10 do
    local top = PsyMuseumBeamAt(x + dx * step, z + dz * step)
    if not top or abs(top - y) > 10 then
      break
    end
    far = step
  end
  return far
end

-- Looks through the room for beams, a part at a time, and fills PsyMuseumBeams. Returns 1 at the end.
-- The room's shape is read from the player's own game, so nothing about it is stored here.
function PsyMuseumFindBeams()
  local room = PsyMuseumRoom
  if not PsyMuseumBeams then
    PsyMuseumBeams, PsyMuseumRow = {}, 0
  end
  for i = 1, 8 do
    local z = room.z1 + PsyMuseumRow * 40
    if z > room.z2 then
      return 1
    end
    -- Every other row is moved half a step, so that a narrow beam isn't missed.
    for x = room.x1 + mod(PsyMuseumRow, 2) * 20, room.x2, 40 do
      local y = PsyMuseumBeamAt(x, z)
      if y and PsyMuseumInside(x, y, z) then
        tinsert(PsyMuseumBeams, {x = x, y = y, z = z})
      end
    end
    PsyMuseumRow = PsyMuseumRow + 1
  end
end

-- Keeps the beams at one height, so that all of them can be reached once Raz is up there: the lowest
-- height that has at least half as many places as the commonest one.
function PsyMuseumLevelBeams(beams)
  local counts, most, chosen = {}, 0, nil
  for i = 1, getn(beams) do
    local band = floor(beams[i].y / 60)
    counts[band] = (counts[band] or 0) + 1
    most = max(most, counts[band])
  end
  for band, count in counts do
    if count * 2 >= most and (not chosen or band < chosen) then
      chosen = band
    end
  end
  local kept = {}
  for i = 1, getn(beams) do
    if chosen and abs(beams[i].y - chosen * 60 - 30) <= 60 then
      tinsert(kept, beams[i])
    end
  end
  return kept
end

function PsyMuseumSpread(ax, az, bx, bz)
  return (ax - bx) * (ax - bx) + (az - bz) * (az - bz)
end

-- Picks up to count places that are far from each other, each in the middle of its beam.
function PsyMuseumPickBeams(beams, count)
  local picked = {}
  while getn(picked) < count do
    local best, far = nil, 0
    for i = 1, getn(beams) do
      local b, near = beams[i], 1000000000
      -- The first is the one farthest from the side door, where the player comes in.
      if not picked[1] then
        near = PsyMuseumSpread(b.x, b.z, 7620, -8474)
      end
      for j = 1, getn(picked) do
        near = min(near, PsyMuseumSpread(b.x, b.z, picked[j].x, picked[j].z))
      end
      if not b.used and near > far then
        best, far = b, near
      end
    end
    if not best or far < 300 * 300 then
      break
    end
    best.used = 1
    local east, west = PsyMuseumReach(best.x, best.y, best.z, 1, 0), PsyMuseumReach(best.x, best.y, best.z, -1, 0)
    local north, south = PsyMuseumReach(best.x, best.y, best.z, 0, 1), PsyMuseumReach(best.x, best.y, best.z, 0, -1)
    -- A post or a hook has no length to walk along.
    if max(min(east, west), min(north, south)) >= 40 then
      local spot = {x = best.x + (east - west) / 2, y = best.y, z = best.z + (north - south) / 2, facing = 0}
      if east + west > north + south then
        spot.facing = 90
      end
      tinsert(picked, spot)
    end
  end
  return picked
end

function PsyMuseumHideSecrets(doors)
  if PsyMuseumHidden or not PsyMuseumFindBeams() then
    return
  end
  PsyMuseumHidden = 1
  local spots = PsyMuseumPickBeams(PsyMuseumLevelBeams(PsyMuseumBeams), getn(PsyMuseumSecrets))
  for i = 1, getn(spots) do
    local s, at = PsyMuseumSecrets[i], spots[i]
    if s.level then
      PsyMuseumDoor(s.name, nil, s.model, at.x, at.y + 1, at.z, at.facing, s.level, s.title, doors, 1)
    else
      local e = PsyMuseumAdd(s.name, nil, s.model, at.x, at.y + 1, at.z, at.facing, "Read the hidden note", PsyMuseumRead, 1)
      if e then
        e.PsyMuseumPages = s.pages
      end
    end
  end
  -- Only once there is something to find
  if spots[1] then
    tinsert(PsyMuseumStands[1].pages, "Some of this museum is hidden. Look up at the beams.")
  end
end

-- Comes back in at the lodge's side door.
function PsyMuseumReturn()
  local game = Global.saved and Global.saved.Global
  if game then game.PsyMuseumExhibit = nil end
  PsyMuseumInExhibit = nil
  PsyMuseumExhibitFinished = 1
  Global:save("teleport", "fromCAMA2", "levelLoad")
  LoadNewLevel("CALI")
end

-- Takes the campers, shop and pickups out of the lodge, and closes its exits.
function PsyMuseumClear()
  for i = 1, getn(PsyMuseumRemove) do
    local e = FindScriptObject(PsyMuseumRemove[i], 1)
    if e then
      if e.shutUp then e:shutUp() end
      if e.stopRant then e:stopRant() end
      e:killSelf()
    end
  end
  for i, name in {"CALItoCAMA1", "CALItoCAMA2"} do
    local e = FindScriptObject(name, 1)
    if e and not e.PsyMuseumClosed then
      e.PsyMuseumClosed = 1
      e:disable()
      e:setState(nil)
      DeletePrintMessages()
    end
  end
end

function PsyMuseumLodge(doors)
  local scenes = Global.cutsceneScript
  if scenes then
    scenes.runCutscene = PsyMuseumNothing
    scenes.runCutsceneWithSettings = PsyMuseumNothing
  end
  -- Some objects turn up a little after the level starts.
  PsyMuseumTicks = (PsyMuseumTicks or 0) + 1
  if PsyMuseumTicks <= 10 then
    PsyMuseumClear()
  end
  if PsyMuseumBuilt then
    return
  end
  PsyMuseumBuilt = 1
  for i = 1, getn(PsyMuseumStands) do
    local s = PsyMuseumStands[i]
    local e = PsyMuseumAdd(s.name, s.label, s.model, s.x, 1, s.z, s.facing, "Read about " .. s.label, PsyMuseumRead)
    if e then
      e.PsyMuseumPages = s.pages
    end
  end
  PsyMuseumDoor("Door", 1, "Franke", 7620, 1, -8474, -60, "ACTIONLAND", "ActionLand", doors)
  if PsyMuseumHasGallery() then
    PsyMuseumDoor("GalleryDoor", 1, "Duster", 7920, 1, -8200, 0, "MUSGALLERY", "Prototype Gallery", 1)
  end
end

-- The gallery is a separate copy of ActionLand. Its models are supplied by the player.
PsyMuseumExhibits = {
  {name = "VaultReel", label = "Vault reel", model = "GlobalModels/Objects/HeldObjects/bv_vault_reel.plb", scale = 1,
    pages = {"This reel is in the February 2005 Xbox build's Waterloo World pack.",
      "The gallery uses the model from that build and available PC textures."}},
  {name = "CircusFlaps", label = "Meat Circus flaps", model = "Levels/MC_MeatCircus/Props/phase2flaps.plb", scale = 0.3,
    pages = {"This model is in the February 2005 Xbox build's Meat Circus pack.",
      "It was listed for the second phase. The gallery uses available PC textures."}}
}

function PsyMuseumGalleryObject(s, x, y, z)
  local e = SpawnScript("Global.Props.Geometry", "PsyMuseum" .. s.name, "self.meshName='" .. s.model .. "' self.bInteresting=1", 1)
  if not e then return end
  SetPhysicsFlag(e, PHYSICS_COLLIDEE, 0)
  e:setPosition(x, y + 30, z)
  if SetScale then SetScale(e, s.scale, s.scale, s.scale) end
  e.proximityLine = "Read about " .. s.label
  e.onItem = PsyMuseumRead
  e.stateTalk = PsyMuseumTalk
  e.PsyMuseumPages = s.pages
  DisplayText3(s.label, x, y + 180, z, 0, 0)
end

-- Place exhibits on nearby level ground, clear of walls and the arrival point.
function PsyMuseumGallery()
  if PsyMuseumGalleryBuilt or not PsyMuseumBuilt then return end
  PsyMuseumGalleryBuilt = 1
  local x, y, z = Global.player:getPosition()
  local offsets = {{350, 0}, {-350, 0}, {0, 350}, {0, -350}, {500, 350}, {-500, 350}, {500, -350}, {-500, -350}}
  local used = {}
  for i = 1, getn(PsyMuseumExhibits) do
    for j = 1, getn(offsets) do
      if not used[j] then
        local tx, tz = x + offsets[j][1], z + offsets[j][2]
        local hit, ground, slope = PsyMuseumTouch(tx, y + 120, tz, tx, y - 160, tz)
        if hit and slope > 0.8 and not PsyMuseumTouch(x, y + 80, z, tx, ground + 80, tz) then
          used[j] = 1
          PsyMuseumGalleryObject(PsyMuseumExhibits[i], tx, ground + 1, tz)
          break
        end
      end
    end
  end
end

-- Adds the way back to the museum, once Raz stands still in a level that he came to from it.
function PsyMuseumAddReturn(level)
  if PsyMuseumBuilt then
    return
  end
  if level == "ACTI" then
    PsyMuseumBuilt = 1
    -- Ahead of where Raz arrives, on the floor below him, and facing him
    PsyMuseumAdd("Return", "To the museum", "Sheegor", -1424, 139, -132, -150, "Go back to the museum", PsyMuseumReturn)
    return
  end
  local x, y, z = Global.player:getPosition()
  local still = PsyMuseumLastY and abs(y - PsyMuseumLastY) < 5
  PsyMuseumLastY = y
  PsyMuseumArrived = (PsyMuseumArrived or 0) + 1
  if not still and PsyMuseumArrived < 10 then
    return
  end
  PsyMuseumBuilt = 1
  -- On the floor near Raz where nothing is in between, or else right where he is
  local spot = {x, y, z, 0}
  for i, way in {{0, 1, 180}, {0.7, 0.7, -135}, {-0.7, 0.7, 135}, {1, 0, -90}, {-1, 0, 90}, {0.7, -0.7, -45}, {-0.7, -0.7, 45}, {0, -1, 0}} do
    local tx, tz = x + way[1] * 300, z + way[2] * 300
    if not PsyMuseumTouch(x, y + 80, z, tx, y + 80, tz) then
      local hit, ground, level = PsyMuseumTouch(tx, y + 80, tz, tx, y - 80, tz)
      if hit and level > 0.8 then
        spot = {tx, ground + 1, tz, way[3]}
        break
      end
    end
  end
  PsyMuseumAdd("Return", "To the museum", "Sheegor", spot[1], spot[2], spot[3], spot[4], "Go back to the museum", PsyMuseumReturn, 1)
end

-- 1 in the lodge, and in the levels that it has ways into. The game gives the first four letters only.
-- Without the mark, the lodge is part of a story save that was loaded during a visit.
function PsyMuseumIn(level, doors)
  if level == "CALI" then
    return not PsyLauncherReached or PsyLauncherVisitMark()
  end
  if level == "MUSG" and PsyMuseumHasGallery() then return 1 end
  if doors and level == "ACTI" then
    return 1
  end
  for i = 1, getn(PsyMuseumSecrets) do
    if doors and PsyMuseumSecrets[i].level and strsub(PsyMuseumSecrets[i].level, 1, 4) == level then
      return 1
    end
  end
end

-- Sets up the level that the player is in.
function PsyMuseumLevel(level, doors)
  if not Global.player then
    return
  end
  if level == "CALI" then
    PsyMuseumLodge(doors)
    PsyMuseumHideSecrets(doors)
    PsyMuseumCheckDoor()
  else
    PsyMuseumAddReturn(level)
    if level == "MUSG" then PsyMuseumGallery() end
    PsyLauncherWayOut("the museum", PsyMuseumReturn)
  end
end

-- The door on the start menu's brain is number 5, after the game's four. It's the Load door's model,
-- turned around the middle of the brain, which is at 0, 0, 0. That puts it at -211, 419, -183.
PsyMuseumDoorTurn = -40

-- The game's texts are per door, so Options' text is borrowed while Raz is at this one.
function PsyMuseumDoorText(show)
  local text = Global.StringTable.Global
  if show then
    PsyMuseumOldText = text.GLZZ004TO
    text.GLZZ004TO = "Press /AButton/ to Visit the Museum"
    DrawMainMenuText(4)
  elseif PsyMuseumOldText then
    HideMainMenuText(4)
    text.GLZZ004TO = PsyMuseumOldText
    PsyMuseumOldText = nil
  end
end

-- Flies into the door and fades out. The line suits the Load door, and is turned with this one.
function PsyMuseumDoorCamera(menu)
  local s, c = sin(PsyMuseumDoorTurn), cos(PsyMuseumDoorTurn)
  local x, y, z = -624.5 * c - 408.4 * s, 408.4 * c - 624.5 * s, -199.4
  local dx, dy, dz = 0.81 * c + 0.58 * s, 0.81 * s - 0.58 * c, 0.05
  local ax, ay, az = VectorToEuler(dx, dy, dz)
  local fov = GetCameraFieldOfView()
  SetCamera(kCAMERA_SCRIPT)
  local cx, cy, cz = GetCameraPosition()
  local ox, oy, oz = GetCameraOrientation()
  local path = {}
  path[0] = {xpos = cx, ypos = cy, zpos = cz, xang = ox, yang = oy, zang = oz, field_of_view = fov}
  for i, d in {-800, 0, 250} do
    path[i] = {xpos = x + dx * d, ypos = y + dy * d, zpos = z + dz * d, xang = ax, yang = ay, zang = az, field_of_view = fov}
  end
  RunCameraPath(CreateCameraPath(path, 1.5, 0.25, 0.25, 1), 0)
  menu:sleep(0.9)
  FadeToColor(0, 0, 0, 0, 0, 0, 0, 0, 255, 0, 0.4)
end

-- A state of the menu's script. PsyMuseumDoorTick loads the lodge once saving is off.
function PsyMuseumDoorEnter(menu)
  PauseMenuControlHandler(1)
  Global.player:doNothing()
  LoadAnim(menu.playerDart, "Anims/DartNew/MainMenu_Jump.jan", 0, 0, 1)
  menu:sleep(0.2)
  LoadAnim(menu.Doors[5], menu.DoorOpenAnim[5], 0, 0, 1)
  PlaySound(nil, menu.DoorOpen)
  while IsPlayingAnim(menu.playerDart, "MainMenu_Jump.jan") == 1 do
    Yield()
  end
  PsyMuseumDoorText(nil)
  PsyMuseumEntering = 1
  PsyMuseumDoorCamera(menu)
  while 1 do
    Yield()
  end
end

-- A state of the door. Until Raz's opening walk is over, bDiableTriggers (the game's spelling) is 1,
-- and changing the menu's state would stop the walk's script.
function PsyMuseumDoorWatch(door)
  local menu = Global.levelScript
  local at
  while 1 do
    if menu.bStartPressed == 1 and menu.bDiableTriggers ~= 1 and not PsyMuseumEntering then
      local x, y, z = Global.player:getPosition()
      local near = GetDistance(x, y, z, -211, 419, -183) < 95
      if near and not at then
        at = 1
        menu.currentDoor = 5
        PsyMuseumDoorText(1)
        PlaySound(nil, menu.TextUp)
        menu:setState("CrackDoor")
      elseif at and not near then
        at = nil
        PsyMuseumDoorText(nil)
        if menu.currentDoor == 5 then
          menu:setState("CloseCrackedDoor")
        end
      end
    end
    Yield()
  end
end

-- Use models available in every level. The menu cannot load props from another level's pack.
-- A menu slot is borrowed only while the player is within reach of an object.
-- The prompts in the game's languages: GetLanguage() is 2 for French and 3 for German, and anything else
-- gets English. The game reads these as Latin-1, so accented letters are written as their byte numbers.
function PsyBrainText(menu)
  local all = {
    {new="Press /AButton/ to Start Single Player", continue="Press /AButton/ to Continue Single Player",
      load="Press /AButton/ to Load Single Player", join="Press /AButton/ to Join Multiplayer",
      profile="Press /AButton/ for Profile & Options", host="Press /AButton/ to Host Multiplayer",
      museum="Press /AButton/ to Visit the Museum"},
    {new="Appuyez sur /AButton/ pour commencer en solo", continue="Appuyez sur /AButton/ pour continuer en solo",
      load="Appuyez sur /AButton/ pour charger une partie solo",
      join="Appuyez sur /AButton/ pour rejoindre le multijoueur",
      profile="Appuyez sur /AButton/ pour ouvrir le profil et les options",
      host="Appuyez sur /AButton/ pour h\233berger en multijoueur",
      museum="Appuyez sur /AButton/ pour visiter le mus\233e"},
    {new="/AButton/ dr\252cken, um ein Einzelspieler-Spiel zu starten",
      continue="/AButton/ dr\252cken, um ein Einzelspieler-Spiel fortzusetzen",
      load="/AButton/ dr\252cken, um ein Einzelspieler-Spiel zu laden",
      join="/AButton/ dr\252cken, um dem Mehrspielerspiel beizutreten",
      profile="/AButton/ dr\252cken f\252r Profil & Optionen",
      host="/AButton/ dr\252cken, um ein Mehrspielerspiel zu hosten",
      museum="/AButton/ dr\252cken, um das Museum zu besuchen"}
  }
  local text = all[GetLanguage()] or all[1]
  local words = Global.StringTable.Global
  -- The prompts of the game's own three doors
  words.GLZZ001TO, words.GLZZ002TO, words.GLZZ003TO = text.new, text.continue, text.load
  for i, spot in menu.PsyEntries do spot.prompt = text[spot.key] end
end

-- Held objects such as the bacon have no collision in the game, so the library calls this every frame to
-- keep Raz out of it. It's a thin box standing on the bacon's long edge: a middle, half the length along it
-- (z), half the height, and half the thickness (across), with Raz's own width added.
function PsyBrainSolid()
  local menu = Global and Global.levelScript
  if not menu or not menu.PsyEntries or not Global.player then return end
  local x, y, z = Global.player:getPosition()
  local dx, dy, along = x + 533, y + 48, z + 147
  local up = dx * 0.089 + dy * 0.996
  local across = dy * 0.089 - dx * 0.996
  if abs(along) >= 56 or abs(up) >= 124 or abs(across) >= 35 then return end
  -- Out through the nearer of a face and an end
  local side, ending = 36 - abs(across), 57 - abs(along)
  if ending < side then
    if along < 0 then ending = -ending end
    z = z + ending
  else
    if across < 0 then side = -side end
    x, y = x - 0.996 * side, y + 0.089 * side
  end
  Global.player:setPosition(x, y, z)
end

function PsyBrainAdd(menu)
  local join = SpawnScript("Global.Props.Geometry", "PsyJoinDoor",
    "self.meshName='Levels/Menu/Props/Door2.plb' self.idleAnimation='Anims/MenuBrain/Door2ClosedIdle.jan'", 1)
  if not join then return end
  SetPhysicsFlag(join, PHYSICS_COLLIDEE, 1)
  -- The same small collision as the game's three doors. The mesh's own is far too tall.
  SetEntityCollideSphere(join, 20, 0, 10, 0)
  if SetBaseTexture then SetBaseTexture(join, "Textures/Characters/MindDoor/MindDoor_Sasha.dds") end
  join:setOrientation(0.28, -0.86, 28.95)
  -- Clear of the door below, and raised just enough for its frame to show
  join:setPosition(-49.1, -46.7, -2.8)
  menu.Doors[6] = join
  for i, list in {"DoorLight", "DoorOpenAnim", "DoorCrackedAnim", "DoorCrackedIdleAnim", "DoorClosedIdleAnim"} do
    menu[list][6] = menu[list][2]
  end
  -- The glow as Raz walks up is two lights of the game's third door, which PsyBrainGlow moves over for this one
  if menu.DoorJamLight and menu.DoorRimLight then
    menu.DoorJamLight[6] = menu.DoorJamLight[3]
    menu.DoorRimLight[6] = menu.DoorRimLight[3]
  end
  -- x, y, z is where Raz stands. at, turn and scale place the object, clear of the game's own doors.
  menu.PsyEntries = {
    {key="join", x=-456, y=125, z=27},
    {key="profile", model="Suitcase_Tag", x=-509, y=-39, z=204, at={-544, -68, 198}, turn={20, 90, 95}, scale=4},
    {key="host", model="Raz_Bacon", x=-487, y=-45, z=-159, at={-526, -67, -179}, turn={-16, 90, 95}, scale=5},
  }
  if PsyMuseumHasDoor then
    menu.PsyEntries[4] = {key="museum", model="Duster", x=-263, y=340, z=-301, at={-329, 425, -376}, turn={0, 0, 45}, scale=3}
  end
  PsyBrainText(menu)
  for i, spot in menu.PsyEntries do
    if spot.model then
      local prop = SpawnScript("Global.Props.Geometry", "PsyBrain" .. spot.key,
        "self.meshName='GlobalModels/Objects/HeldObjects/" .. spot.model .. ".plb'", 1)
      if prop then
        SetPhysicsFlag(prop, PHYSICS_COLLIDEE, 1)
        prop:setPosition(spot.at[1], spot.at[2], spot.at[3])
        prop:setOrientation(spot.turn[1], spot.turn[2], spot.turn[3])
        if SetScale then SetScale(prop, spot.scale, spot.scale, spot.scale) end
      end
    end
  end
  local pick = menu.onItemSelected
  menu.onItemSelected = function(self, item)
    local spot = self.PsyNear
    if not spot or self.currentDoor ~= 6 then
      %pick(self, item)
    elseif spot.key == "museum" then
      PsyMuseumDoorText(nil)
      PsyMuseumEntering = 1
    else
      BrainTumblerMultiplayer = spot.key
    end
  end
  menu.PsyMuseumHasDoor = 1
end

-- The step under the Join door: an unseen second object with a collision box of its own. BrainTumblerDoorBox says
-- the multiplayer library has written its model. Without it, the door keeps its small sphere.
function PsyBrainStep(menu)
  if menu.PsyStepDone or BrainTumblerDoorBox ~= 1 or not Global.player or not SetEntityCollideGeometry then return end
  local box = menu.PsyStep
  if not box then
    box = SpawnScript("Global.Props.Geometry", "PsyJoinStep",
      "self.meshName='characters/brain_tumbler_door_box.plb'", 1)
    if not box then return end
    menu.PsyStep = box
    box:setOrientation(0.28, -0.86, 28.95)
    box:setPosition(-49.1, -46.7, -2.8)
  end
  SetEntityCollideGeometry(box)
  if HasCollideGeometry(box) == 1 then
    SetPhysicsFlag(box, PHYSICS_COLLIDEE, 1)
    SetPhysicsFlag(menu.Doors[6], PHYSICS_COLLIDEE, 0)
    menu.PsyStepDone = 1
  end
end

-- Where each of the two lights is turned and placed, for its own door and for the Join door
PsyGlow = {
  DoorJamLight = {home={0, 0, 0, 0, 0, 0}, join={0.28, -0.86, 28.95, -49.1, -46.7, -2.8}},
  DoorRimLight = {home={0, 0, 0, 8.6, 65.5, 0}, join={0.28, -0.86, 28.95, -73.3, 14.8, -2.4}}
}

-- Lights them on the Join door while it is highlighted, and puts them back dark. The game's walk-up only lights
-- the game's own doors.
function PsyBrainGlow(menu)
  if not menu.DoorJamLight or not menu.DoorRimLight or not SetEntityAlpha then return end
  local on = nil
  if menu.PsyNear and menu.PsyNear.key == "join" then on = 1 end
  if on == menu.PsyGlowOn then return end
  menu.PsyGlowOn = on
  for list, spot in PsyGlow do
    local light = menu[list][3]
    if type(light) == "table" then
      local to, alpha = spot.home, 0
      if on then
        to = spot.join
        alpha = menu.kMAXOPACITY
        if list == "DoorRimLight" then alpha = 1 end
      end
      SetEntityAlpha(light, 0)
      light:setOrientation(to[1], to[2], to[3])
      light:setPosition(to[4], to[5], to[6])
      SetEntityAlpha(light, alpha)
    end
  end
end

function PsyBrainTick(menu)
  PsyBrainStep(menu)
  if menu.bStartPressed ~= 1 or menu.bDiableTriggers == 1 or not Global.player then return end
  if PsyStartJoin then
    PsyStartJoin = nil
    PsyStartJoinUsed = 1
    Global.player:setPosition(-456, 125, 27)
    BrainTumblerMultiplayer = "join"
  end
  if menu.PsyClosingJoin and not menu.PsyNear then
    menu.PsyClosingJoin = nil
    if menu.currentDoor == 6 and menu.PsyPrevious and menu.PsyPrevious ~= 6 then
      menu.currentDoor = menu.PsyPrevious
    end
  end
  local x, y, z = Global.player:getPosition()
  local near
  for i, spot in menu.PsyEntries do
    if GetDistance(x, y, z, spot.x, spot.y, spot.z) < 85 then near = spot end
  end
  if near == menu.PsyNear then PsyBrainGlow(menu) return end
  if menu.PsyNear then
    PsyMuseumDoorText(nil)
    if menu.currentDoor == 6 then
      if menu.PsyNear.key == "join" then
        menu:setState("CloseCrackedDoor")
        if not near then menu.PsyClosingJoin = 1 end
      else
        menu.currentDoor = menu.PsyPrevious
      end
    end
  end
  menu.PsyNear = near
  if near then
    if menu.currentDoor ~= 6 then menu.PsyPrevious = menu.currentDoor end
    menu.PsyClosingJoin = nil
    menu.currentDoor = 6
    local text = Global.StringTable.Global
    if not PsyMuseumOldText then PsyMuseumOldText = text.GLZZ004TO end
    text.GLZZ004TO = near.prompt
    DrawMainMenuText(4)
    PlaySound(nil, menu.TextUp)
    PsyBrainGlow(menu)
    if near.key == "join" then menu:setState("CrackDoor") end
  else
    PsyBrainGlow(menu)
  end
end

-- Adds the door, once in each start menu.
function PsyMuseumAddMenuDoor()
  local menu = Global.levelScript
  if menu.PsyEntries then PsyBrainTick(menu) return end
  if menu.PsyMuseumHasDoor or not Global.player or not menu.bDiableTriggers or not menu.DoorClosedIdleAnim then
    return
  end
  if PsySharedBrain then PsyBrainAdd(menu) return end
  local door = SpawnScript("Global.Props.Geometry", "PsyMuseumMenuDoor",
    "self.meshName='Levels/Menu/Props/Door1.plb' self.idleAnimation='Anims/MenuBrain/Door1ClosedIdle.jan'", 1)
  if not door then
    return
  end
  menu.PsyMuseumHasDoor = 1
  SetPhysicsFlag(door, PHYSICS_COLLIDEE, 0)
  door:setOrientation(0, 0, PsyMuseumDoorTurn)
  -- A little off the brain, which would show through the open door
  door:setPosition(-7, 14, 0)
  -- Sasha's door is laid out like the menu's doors, and the start menu already has its texture.
  SetBaseTexture(door, "Textures/Characters/MindDoor/MindDoor_Sasha.dds")
  menu.Doors[5] = door
  -- The Load door is number 3.
  for i, list in {"DoorLight", "DoorOpenAnim", "DoorCrackedAnim", "DoorCrackedIdleAnim", "DoorClosedIdleAnim"} do
    menu[list][5] = menu[list][3]
  end
  local pick = menu.onItemSelected
  menu.onItemSelected = function(self, item)
    if self.currentDoor == 5 then
      self:setState("PsyMuseumEnter")
    else
      %pick(self, item)
    end
  end
  menu.statePsyMuseumEnter = PsyMuseumDoorEnter
  door.statePsyMuseumWatch = PsyMuseumDoorWatch
  door:setState("PsyMuseumWatch")
end

-- True once the player has converted the PS2 levels.
function PsyMuseumHasActionLand()
  -- The folders that native/levels/cut-levels.cpp puts them in. The Mac game also reads from Resources.
  for i, place in {"WorkResource/", "Resources/WorkResource/"} do
    for j, folder in {"PCLevelPackFiles", "MacLevelPackFiles", "LevelPackFiles"} do
      local file = openfile and openfile(place .. folder .. "/ACTIONLAND.ppf", "rb")
      if file then
        closefile(file)
        return 1
      end
    end
  end
end

function PsyMuseumHasGallery()
  for i, place in {"WorkResource/", "Resources/WorkResource/"} do
    for j, folder in {"PCLevelPackFiles", "MacLevelPackFiles", "LevelPackFiles"} do
      local base = place .. folder .. "/"
      local manifest = openfile and openfile(base .. "brain-tumbler-MUSGALLERY.txt", "rb")
      if manifest then
        closefile(manifest)
        local level = openfile(base .. "MUSGALLERY.ppf", "rb")
        local audio = openfile(base .. "MUSGALLERY.apf", "rb")
        if level then closefile(level) end
        if audio then closefile(audio) end
        if level and audio then return 1 end
      end
    end
  end
end

-- Loads the lodge as a new game, with the visit's mark. The start menu ignores this for a moment after
-- it appears, so it's tried again. If the lodge won't load, the start menu starts over with saving on.
function PsyMuseumDoorLoad(level)
  PsyMuseumWait = (PsyMuseumWait or 1) - 1
  if PsyMuseumWait <= 0 then
    PsyMuseumWait = 5
    PsyMuseumTries = (PsyMuseumTries or 0) + 1
    if PsyMuseumTries > 6 then
      if level == "STMU" then
        PsyMuseumEntering, PsyMuseumTries, PsyMuseumWait = nil, nil, nil
      end
      ReturnToStartMenu()
      return
    end
    Global:prepareNewGame()
    PsyLauncherVisitMark(1)
    Global.saved.Global.bLoadedFromMainMenu = 1
    LoadNewLevel("CALI")
  end
end

-- The museum from the door on the start menu. While PsyMuseumBlockSaves is set, the launcher's library
-- keeps saving off. PsyLauncherSavesBlocked says that it is.
function PsyMuseumDoorTick()
  local level = strupper(GetCurrentLevelName() or "")
  -- Between two levels, the name is empty while the game before it is still there. Saving stays as it is.
  if level == "" then
    PsyMuseumBlockSaves = PsyLauncherSavesBlocked
    return 1
  end
  -- Quit to Title keeps the Lua globals of the level before it.
  if level ~= PsyMuseumLast then
    if PsyMuseumLast and level == "STMU" then
      PsyMuseumEntering, PsyMuseumTries, PsyMuseumWait = nil, nil, nil
    end
    PsyMuseumLast = level
    PsyMuseumBuilt, PsyMuseumTicks, PsyMuseumHidden, PsyMuseumBeams = nil, nil, nil, nil
    PsyMuseumGalleryBuilt = nil
    PsyMuseumArrived, PsyMuseumLastY, PsyLauncherWayTicks = nil, nil, nil
  end
  local game = Global.saved and Global.saved.Global
  if PsyMuseumEntering then
    PsyMuseumBlockSaves = 1
    if level ~= "CALI" then
      if PsyLauncherSavesBlocked then
        PsyMuseumDoorLoad(level)
      end
      return 1
    end
    PsyMuseumEntering, PsyMuseumTries, PsyMuseumWait = nil, nil, nil
  end
  if game and game.PsyLauncherVisit then
    if level ~= "STMU" and level ~= "CABU" then
      PsyMuseumBlockSaves = 1
      local doors = PsyMuseumHasActionLand()
      if PsyMuseumIn(level, doors) then
        PsyMuseumLevel(level, doors)
      else
        PsyMuseumEntering = 1
      end
      return 1
    end
    -- Back at the start menu. Nothing from the visit may be left for a save.
    Global:prepareNewGame()
  end
  -- The player's own story, also when it was loaded from the museum's journal
  PsyMuseumBlockSaves = nil
  if level == "STMU" and not PsyLauncherSavesBlocked then
    PsyMuseumAddMenuDoor()
  end
end

-- Returns 1 in the museum, so that no other level is started. The library sets PsyMuseumHasDoor when the
-- game wasn't started in a leftover level or the museum, or once the player has left it.
function PsyMuseumTick()
  local level = strupper(GetCurrentLevelName and GetCurrentLevelName() or "")
  local game = Global and Global.saved and Global.saved.Global
  if game and game.PsyMuseumExhibit then PsyMuseumInExhibit = 1 end
  if level == "CALI" and PsyMuseumInExhibit and not PsyMuseumGoing then
    PsyMuseumInExhibit = nil
    PsyMuseumExhibitFinished = 1
    if game then game.PsyMuseumExhibit = nil end
  end
  -- Return to the lodge even if the game clears its saved state on Quit to Title.
  if level == "STMU" and PsyMuseumInExhibit then
    if game then game.PsyMuseumExhibit = nil end
    PsyMuseumInExhibit = nil
    PsyMuseumEntering = 1
  end
  -- A Museum launched from Cut Content has no start-menu door.
  if not PsyMuseumHasDoor and PsyMuseumEntering and
     (PsyLauncherOn("cut_level_museum") or PsyLauncherOn("cut_level_museum_doors")) then
    if level ~= "CALI" then
      PsyMuseumBlockSaves = 1
      if PsyLauncherSavesBlocked and level ~= "" then PsyMuseumDoorLoad(level) end
      return 1
    end
    PsyMuseumEntering, PsyMuseumTries, PsyMuseumWait = nil, nil, nil
  end
  -- The shared menu can work without save protection. The Museum door still needs it.
  if PsySharedBrain and not PsyMuseumHasDoor and not PsyLauncherOn("cut_level_museum") and
     not PsyLauncherOn("cut_level_museum_doors") then
    if level == "STMU" and Global and Global.levelScript then PsyMuseumAddMenuDoor() end
    return
  end
  if PsyMuseumHasDoor then
    if Global.levelScript then
      return PsyMuseumDoorTick()
    end
    return
  end
  local doors = PsyLauncherOn("cut_level_museum_doors")
  if not doors and not PsyLauncherOn("cut_level_museum") then
    return
  end
  if not PsyLauncherSavesBlocked then
    PsyLauncherSayBlocked()
    return 1
  end
  if not Global.levelScript then
    return 1
  end
  local level = strupper(GetCurrentLevelName() or "")
  if PsyLauncherVisit("CALI", PsyMuseumIn(level, doors)) then
    PsyMuseumLevel(level, doors)
  end
  return 1
end
