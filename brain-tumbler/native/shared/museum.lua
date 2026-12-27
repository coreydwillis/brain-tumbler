-- The museum in the Main Lodge, for the launcher's Visit the Museum button and the door on the start
-- menu. See docs/museum.md. Lua 4.0, like shared/tweaks/tweaks.lua. psytweaks.h loads this after it.
-- Loading a level clears every Lua global, so this is loaded again in each level.

-- Panels fit about 350 letters. They state confirmed facts only. The sources are in docs/museum.md.
PsyMuseumStands = {
  {name = "Versions", label = "Versions", model = "Quentin", x = 5520, z = -7780, facing = 60, pages = {
    "Psychonauts came out on Xbox, PC and PlayStation 2 in 2005. Patch 1.04, from October 2005, is the last official patch for the PC discs.",
    "The Steam update of September 29, 2011 added achievements, cloud saves and an easier Meat Circus.",
    "This museum is a fan project. It isn't made or endorsed by Double Fine."}},
  {name = "MeatCircus", label = "Meat Circus", model = "Phoebe", x = 6540, z = -8230, facing = 0, pages = {
    "The Steam update of September 29, 2011 made Meat Circus easier. Little Oly starts the escort with 60 health instead of 20.",
    "Knives fly at 2500 instead of 4000, and no longer knock Raz back. The father's second attack was taken out, and the rising water now stops at a set height."}},
  {name = "PS2Levels", label = "PS2 Test Levels", model = "Vernon", x = 7140, z = -8300, facing = 0, pages = {
    "The US PS2 disc still has 11 test levels and early maps that the PC game doesn't. ActionLand was a gym for testing how Raz moves.",
    "Combat Test has several fighting areas. Early Nightmares is the largest of the 11, and has scenery only. Gravity Cube has gravity on every side."}},
  {name = "Dec2004", label = "Xbox, December 2004", model = "Kitty", x = 7320, z = -7180, facing = 180, pages = {
    "This Xbox build is from December 17, 2004, four months before release. It has 30 level files. The asylum interior, the Milkman, Napoleon, Black Velvetopia, Gloria's Theater and Meat Circus aren't in it.",
    "It has scripts for a journal, and for a train, a biplane, a gunship and tanks in Lungfishopolis. Its PSI Challenge Markers have symbols on them."}},
  {name = "Feb2005", label = "Xbox, February 2005", model = "Milka", x = 6000, z = -6700, facing = 180, pages = {
    "This Xbox build is from February 14, 2005, two months before release. It has the same 50 level files as the finished game.",
    "It has files for two fruit carts in Black Velvetopia, a spy prison in Waterloo World, and a dowsing rod counter on the screen."}}}

PsyMuseumRemove = {
  "Quentin", "Phoebe", "Vernon", "Dogen", "Franke", "Kitty", "Milka", "turntable", "drums",
  "FordShopController", "Spatula", "Ford", "DreamFluff", "PSIChallengeCore", "DowsingRod", "CobwebDuster",
  "PSIBallColor", "MentalMagnet", "CobwebDusterGrabber", "CobwebDusterFX", "BurgerSizzleSoundSource",
  "scavVoodooDollie"}

function PsyMuseumNothing()
end

-- Adds a character that calls use(self) when the player presses the Use button beside it.
function PsyMuseumAdd(name, label, model, x, y, z, facing, prompt, use)
  local idle, height = "campkids/breathe", 189
  if model == "Sheegor" then
    idle, height = "shegore/posea_breathe", 250
  end
  local e = SpawnScript("Global.Props.Geometry", "PsyMuseum" .. name, "self.meshName='Characters/" .. model ..
    ".plb' self.idleAnimation='anims/" .. idle .. ".jan' self.bInteresting=1 self.collSphereRadius=55 self.height=150", 1)
  if not e then
    return
  end
  e:setPosition(x, y, z)
  e:setOrientation(0, facing, 0)
  e.proximityLine = prompt
  e.onItem = use
  DisplayText3(label, x, y + height, z, 0, facing)
  return e
end

-- Each use shows the next page.
function PsyMuseumRead(self)
  local pages = self.PsyMuseumPages
  local page = self.PsyMuseumPage or 1
  AddTutorialBox(pages[page] .. " (" .. page .. " of " .. getn(pages) .. ")")
  if page == getn(pages) then
    page = 0
  end
  self.PsyMuseumPage = page + 1
end

function PsyMuseumClosed()
  AddTutorialBox("ActionLand is behind this door. To open it, choose your PS2 disc image in Brain Tumbler, in Settings > Cut Content.")
end

function PsyMuseumLeave()
  LoadNewLevel("ACTIONLAND")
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
  if doors then
    PsyMuseumAdd("Door", "To ActionLand", "Franke", 7620, 1, -8474, -60, "Go to ActionLand", PsyMuseumLeave)
  else
    PsyMuseumAdd("Door", "ActionLand (closed)", "Franke", 7620, 1, -8474, -60, "Look at the door", PsyMuseumClosed)
  end
end

-- Loads the lodge as a new game, and marks that game as the museum's. The start menu ignores this
-- for a moment after it appears, so it's tried again.
function PsyMuseumGo()
  PsyMuseumWait = (PsyMuseumWait or 1) - 1
  if PsyMuseumWait <= 0 then
    PsyMuseumWait = 5
    Global:prepareNewGame()
    Global.saved.Global = Global.saved.Global or {}
    Global.saved.Global.bLoadedFromMainMenu = 1
    Global.saved.Global.PsyMuseum = 1
    LoadNewLevel("CALI")
  end
end

-- Sets up the level that the player is in. Returns nil when it isn't one of the museum's.
function PsyMuseumLevel(level, doors)
  if level == "CALI" then
    if Global.player then
      PsyMuseumLodge(doors)
    end
    return 1
  elseif level == "ACTI" and doors then
    if Global.player and not PsyMuseumBuilt then
      PsyMuseumBuilt = 1
      -- Ahead of where Raz arrives, on the floor below him, and facing him
      PsyMuseumAdd("Return", "To the museum", "Sheegor", -1424, 139, -132, -150, "Go back to the museum", PsyMuseumReturn)
    end
    return 1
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

-- Adds the door, once in each start menu.
function PsyMuseumDoor()
  local menu = Global.levelScript
  if menu.PsyMuseumDoor or not Global.player or not menu.bDiableTriggers or not menu.DoorClosedIdleAnim then
    return
  end
  menu.PsyMuseumDoor = 1
  local door = SpawnScript("Global.Props.Geometry", "PsyMuseumMenuDoor",
    "self.meshName='Levels/Menu/Props/Door1.plb' self.idleAnimation='Anims/MenuBrain/Door1ClosedIdle.jan'", 1)
  if not door then
    return
  end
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
  local file = openfile and openfile("WorkResource/PCLevelPackFiles/ACTIONLAND.ppf", "rb")
  if file then
    closefile(file)
    return 1
  end
end

-- The museum from the door on the start menu. While PsyMuseumBlockSaves is set, the launcher's library
-- keeps saving off. PsyLauncherSavesBlocked says that it is.
function PsyMuseumDoorTick(level)
  local game = Global.saved and Global.saved.Global
  if PsyMuseumEntering then
    PsyMuseumBlockSaves = 1
    if level ~= "CALI" then
      if PsyLauncherSavesBlocked then
        PsyMuseumGo()
      end
      return 1
    end
    PsyMuseumEntering = nil
  end
  if game and game.PsyMuseum then
    if level ~= "STMU" then
      PsyMuseumBlockSaves = 1
      if not PsyMuseumLevel(level, PsyMuseumHasActionLand()) then
        PsyMuseumEntering = 1
      end
      return 1
    end
    -- Back at the start menu
    game.PsyMuseum = nil
  end
  -- The player's own story, also when it was loaded from the museum's journal
  PsyMuseumBlockSaves = nil
  if level == "STMU" and not PsyLauncherSavesBlocked and PsyMuseumDoor then
    PsyMuseumDoor()
  end
end

-- Returns 1 in the museum, so that no other level is started.
function PsyMuseumTick()
  if not Global.levelScript then
    return
  end
  local level = strupper(GetCurrentLevelName() or "")
  -- Between two levels, the name is empty while the game before it is still there. Saving stays as it is.
  if level == "" then
    PsyMuseumBlockSaves = PsyLauncherSavesBlocked
    return 1
  end
  -- Quit to Title keeps the Lua globals of the level before it.
  if level ~= PsyMuseumLast then
    PsyMuseumLast = level
    PsyMuseumBuilt = nil
    PsyMuseumTicks = nil
  end
  if PsyMuseumHasDoor then
    return PsyMuseumDoorTick(level)
  end
  local doors = PsyLauncherOn("cut_level_museum_doors")
  if not doors and not PsyLauncherOn("cut_level_museum") then
    return
  end
  if PsyLauncherSavesBlocked and not PsyMuseumLevel(level, doors) then
    PsyMuseumGo()
  end
  return 1
end
