-- The museum in the Main Lodge, for the launcher's Visit the Museum button. See docs/museum.md.
-- Lua 4.0, like shared/tweaks/tweaks.lua. psytweaks.h loads this after it, and only for the museum.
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
  PsyMuseumGoing, PsyMuseumGoingWait = self, 5
  LoadNewLevel(self.PsyMuseumLevel)
end

-- The game says nothing when it can't open a level.
function PsyMuseumCheckDoor()
  if PsyMuseumGoing then
    PsyMuseumGoingWait = PsyMuseumGoingWait - 1
    if PsyMuseumGoingWait <= 0 then
      PsyMuseumGoing.PsyMuseumPages = {"This level didn't open. Choose your PS2 disc image again in Brain Tumbler, in Settings > Cut Content."}
      PsyMuseumRead(PsyMuseumGoing)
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
    local saved = Global.saved.Global
    return not PsyLauncherReached or (saved and saved.PsyLauncherVisit)
  end
  if doors and level == "ACTI" then
    return 1
  end
  for i = 1, getn(PsyMuseumSecrets) do
    if doors and PsyMuseumSecrets[i].level and strsub(PsyMuseumSecrets[i].level, 1, 4) == level then
      return 1
    end
  end
end

-- Returns 1 when the list asks for the museum, so that no other level is started.
function PsyMuseumTick()
  local doors = PsyLauncherOn("cut_level_museum_doors")
  if not doors and not PsyLauncherOn("cut_level_museum") then
    return
  end
  if not PsyLauncherSavesBlocked or not Global.levelScript then
    return 1
  end
  local level = strupper(GetCurrentLevelName() or "")
  if PsyLauncherVisit("CALI", PsyMuseumIn(level, doors)) and Global.player then
    if level == "CALI" then
      PsyMuseumLodge(doors)
      PsyMuseumHideSecrets(doors)
      PsyMuseumCheckDoor()
    else
      PsyMuseumAddReturn(level)
    end
  end
  return 1
end
