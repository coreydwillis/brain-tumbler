-- Gameplay options and original-game fixes, run inside Psychonauts by psygraphics.
-- Lua 4.0: no true/false, no '#', and locals of an outer function need '%'.
-- Loading a level clears every Lua global, so psytweaks.h loads this again and calls
-- PsyLauncherTick about once a second. PsyLauncherTweaks is a list like ",half_damage,".
-- After changing this file, run: python3 scripts/embed_tweaks.py

function PsyLauncherOn(name)
  return strfind(PsyLauncherTweaks or "", "," .. name .. ",", 1, 1)
end

-- Crows can only be scared off and salamanders can't be hit, so they need nothing.
-- ScavengerSquirrel is left out because Raz has to take its acorn.
PsyLauncherAnimals = {
  ["ca.characters.squirrel"] = 1,
  ["ca.characters.cutebird"] = 1,
  ["ca.characters.seagull"] = 1,
}

PsyLauncherPredators = {
  ["global.enemies.bear"] = 1,
  ["global.enemies.cougar"] = 1,
}

function PsyLauncherIgnore()
end

function PsyLauncherNo()
  return 0
end

function PsyLauncherProtect(animal)
  animal.ImmuneToMelee = kMELEEIMMUNE_STANDARD
  animal.ImmuneToPsiBlast = kPSIBLASTIMMUNE_PASSTHROUGH
  animal.Telekinesis = kTKBEHAVIOR_NONE
  animal.firestartResistance = kFS_RESIST_NO_FX
  -- The levitation ball's spikes don't check ImmuneToMelee.
  animal.onNewMoveMelee = PsyLauncherIgnore
  animal.onPsiBlast = PsyLauncherIgnore
end

-- Bears and cougars stay, but they don't notice Raz, so they wander around their home.
-- They keep Raz as their target, because their scripts measure the distance to it.
function PsyLauncherPacify(e)
  PsyLauncherProtect(e)
  e.bIsInvulnerable = 1
  e.onConfusion = PsyLauncherIgnore
  e.isTargetVisible = PsyLauncherNo
  e.shouldBeAwareOfTarget = PsyLauncherNo
  e.checkMelee = PsyLauncherNo
  e.checkRanged = PsyLauncherNo
  e.checkChase = PsyLauncherNo
  e.checkBeeLine = PsyLauncherNo
  e.orientToTarget = PsyLauncherIgnore
  e.onCollideBallNMCollide = PsyLauncherIgnore
  if e.TKClaw then
    e.TKClaw:deactivate()
  end
end

-- ActionActor expects a list of groups of lines. Boyd and Loboto have a plain list of
-- lines, so the game loses "ownerOverride" and they speak Raz's replies themselves.
function PsyLauncherGroupLines(actor)
  for item, response in actor.tDefaultResponse do
    local lines = type(response) == "table" and response.tQuickActivateLines
    if type(lines) == "table" then
      for i = 1, getn(lines) do
        if type(lines[i]) == "table" and lines[i].line then
          lines[i] = {lines[i]}
        end
      end
    end
  end
end

-- Fred looks up lines for his things under names that his dialogue doesn't use.
function PsyLauncherFredProp(self, name)
  local filters = {
    gnome = "ActivateGnomeInsane",
    gurneywheel = "ActivateGurneyWheelInsane",
    teddybear = "ActivateTeddybearInsane",
  }
  local filter = name and filters[strlower(name)]
  if filter and self:isInsane() == 1 then
    self.crh:chatterStart(1, 0, 0, filter)
  end
end

-- Boyd's reply to the hedge trimmers is stored under a name that no item has.
function PsyLauncherBoydTrimmers(boyd)
  local lines = boyd.tDefaultResponse
  if not lines.HedgeTrimmers then
    lines.HedgeTrimmers = lines.HedgeClippers
  end
end

-- At the asylum, Boyd starts his usual talk over his reply to Lili's bracelet.
function PsyLauncherBoydItem(self, item, from)
  if item ~= "LilisBracelet" or Global:loadGlobal("bMMCompleted") == 1 then
    return self.PsyLauncherOldOnItem(self, item, from)
  end
  self.rant:onShutUp()
  self:handleItemResponse(item)
end

function PsyLauncherBoydLineDone(self)
  self.rant:onRant()
end

function PsyLauncherBoydBracelet(boyd)
  local response = boyd.tDefaultResponse.LilisBracelet
  local lines = response and response.tQuickActivateLines and response.tQuickActivateLines[1]
  if type(lines) ~= "table" or type(lines[getn(lines)]) ~= "table" or not boyd.rant then
    return
  end
  lines[getn(lines)].callback = "LineDone"
  boyd.onLineDone = PsyLauncherBoydLineDone
  boyd.PsyLauncherOldOnItem = boyd.onItem
  boyd.onItem = PsyLauncherBoydItem
end

-- The original tests a variable that doesn't exist, so "off" lights the fire again.
function PsyLauncherCleaverFire(self, on)
  if on == 0 then
    self.rLeftCleaverFire:stop(1)
    self.rRtCleaverFire:stop(1)
  else
    self.rLeftCleaverFire:attach(self.rLeftCleaver, nil, 1)
    self.rRtCleaverFire:attach(self.rRtCleaver, nil, 1)
  end
end

function PsyLauncherEntity(a, b)
  local e = b or a
  if type(e) ~= "table" or type(e.Type) ~= "string" then
    return
  end
  local kind = strlower(e.Type)
  if PsyLauncherPredators[kind] then
    -- rAlertTrigger is set at the end of their setup.
    if PsyLauncherOn("peaceful_predators") and e.rAlertTrigger and e.PsyLauncherDone ~= 1 then
      e.PsyLauncherDone = 1
      PsyLauncherPacify(e)
    end
    return
  end
  if e.PsyLauncherDone == 1 then
    return
  end
  if PsyLauncherAnimals[kind] then
    if PsyLauncherOn("protect_animals") then
      e.PsyLauncherDone = 1
      PsyLauncherProtect(e)
    end
  elseif kind == "as.characters.as_fred" then
    if PsyLauncherOn("fix_fred_props") then
      e.PsyLauncherDone = 1
      e.onFredPropActivate = PsyLauncherFredProp
    end
  elseif kind == "mm.characters.boyd" or kind == "as.characters.as_boyd" then
    if PsyLauncherOn("fix_boyd_items") and type(e.tDefaultResponse) == "table" then
      e.PsyLauncherDone = 1
      if kind == "mm.characters.boyd" then
        PsyLauncherBoydTrimmers(e)
      else
        PsyLauncherBoydBracelet(e)
      end
    end
  elseif kind == "mc.characters.butcher" then
    if PsyLauncherOn("fix_cleaver_fire") then
      e.PsyLauncherDone = 1
      e.turnCleaverFireOn = PsyLauncherCleaverFire
    end
  elseif kind == "as.characters.milkman" or kind == "as.characters.lobato" then
    if PsyLauncherOn("fix_raz_lines") and type(e.tDefaultResponse) == "table" then
      e.PsyLauncherDone = 1
      PsyLauncherGroupLines(e)
    end
  end
end

-- Health is kept whole: at less than 1 the game counts Raz as dead.
function PsyLauncherAdjustHealth(self, amount, quiet)
  amount = tonumber(amount)
  if amount and amount < 0 then
    if PsyLauncherOn("no_damage") then
      amount = 0
    else
      local owed = (self.PsyLauncherOwed or 0) - amount / 2
      amount = 0 - floor(owed)
      self.PsyLauncherOwed = owed + amount
    end
  end
  return self.PsyLauncherOldAdjustHealth(self, amount, quiet)
end

function PsyLauncherPlayer(raz)
  local stats = raz.stats
  if type(stats) ~= "table" then
    return
  end
  if (PsyLauncherOn("no_damage") or PsyLauncherOn("half_damage")) and not raz.PsyLauncherOldAdjustHealth then
    raz.PsyLauncherOldAdjustHealth = raz.adjustHealth
    raz.adjustHealth = PsyLauncherAdjustHealth
  end
  if PsyLauncherOn("unlimited_lives") and stats.dartLives and stats.maxLives and stats.dartLives < stats.maxLives then
    stats.dartLives = stats.maxLives
  end
  -- A maximum of -1 is the game's own unlimited ammo at a high rank.
  if PsyLauncherOn("unlimited_ammo") then
    if (stats.psiBlastMaxAmmo or 0) > 0 and (stats.psiBlastAmmo or 0) < stats.psiBlastMaxAmmo then
      stats.psiBlastAmmo = stats.psiBlastMaxAmmo
      SetPsiBlastAmmo(stats.psiBlastAmmo)
    end
    if (stats.confusionMaxAmmo or 0) > 0 and (stats.confusionAmmo or 0) < stats.confusionMaxAmmo then
      stats.confusionAmmo = stats.confusionMaxAmmo
    end
  end
  -- This is the timer that the game starts itself at a high rank.
  if PsyLauncherOn("regenerate_health") and raz.TIMER_HEALTH_REGENERATION and
     not (raz.timersInUse and raz.timersInUse[raz.TIMER_HEALTH_REGENERATION] == 1) then
    raz:initializeHealthRegeneration()
  end
end

-- The same steps as the game's own cheat, but nothing is saved, so turning it off undoes it.
function PsyLauncherEnablePowers()
  EnablePower(kPOWER_ALL)
  Global.player:restorePowerMappings()
  if GetMappedPower(kQUICKPICK_TRIGR) == kPOWER_NONE then
    MapPowerToButton(kPOWER_PSIBLAST, kQUICKPICK_TRIGR)
  end
  if GetMappedPower(kQUICKPICK_WHITE) == kPOWER_NONE then
    MapPowerToButton(kPOWER_LEVITATION, kQUICKPICK_WHITE)
  end
  if GetMappedPower(kQUICKPICK_BLACK) == kPOWER_NONE then
    MapPowerToButton(kPOWER_SHIELD, kQUICKPICK_BLACK)
  end
end

function PsyLauncherUnlockPowers(level)
  -- The game takes his powers away while Raz is a giant.
  if level.PsyLauncherPowersDone == 1 or Global.player.bTKMonsterActive == 1 then
    return
  end
  level.PsyLauncherPowersDone = 1
  level.enableAppropriatePowers = PsyLauncherEnablePowers
  PsyLauncherEnablePowers()
end

function PsyLauncherGiveItem(name, script)
  -- An object with this name that Raz doesn't have is for sale in the shop, so it's left there.
  if Global.player:isInInventory(name) == 1 or FindScriptObject(name, 1) then
    return
  end
  local item = SpawnScript(script, name, "", 1)
  if item then
    Global.player:addToInventory(item, 0, 1)
  end
end

-- Leaves out story items, because the game expects Raz to find those himself.
function PsyLauncherUnlockItems(level)
  if level.PsyLauncherItemsDone == 1 or not level.levelType or level:getLevelName() == "STMU" then
    return
  end
  -- Wait until the level is running and nobody is talking.
  level.PsyLauncherTicks = (level.PsyLauncherTicks or 0) + 1
  if level.PsyLauncherTicks < 5 or (level.cutsceneScript and level.cutsceneScript.cutscenePlaying == 1) then
    return
  end
  level.PsyLauncherItemsDone = 1
  -- These also stop the explanation that each item opens the first time.
  for i, flag in {"SeenDusterTutorial", "SeenDowsingRodTutorial", "DreamFluffCollected",
                  "bHasMentalMagnet", "bCanChangePSIBallColor"} do
    Global:saveGlobal(flag, 1)
  end
  PsyLauncherGiveItem("CobwebDuster", "Global.Collectibles.CobwebDuster")
  PsyLauncherGiveItem("SmellingSalts", "Global.Collectibles.SmellingSalts")
  PsyLauncherGiveItem("Bacon", "Global.Props.InstaHintFordItem")
  for i = 1, 3 - (Global:loadGlobal("DreamFluffsInInv") or 0) do
    local n = 1
    while Global.player:isInInventory("LauncherDreamFluff" .. n) == 1 do
      n = n + 1
    end
    PsyLauncherGiveItem("LauncherDreamFluff" .. n, "Global.Collectibles.DreamFluff")
  end
  -- These two aren't loaded inside minds.
  if level.levelType == "real" then
    PsyLauncherGiveItem("DowsingRod", "Global.Collectibles.DowsingRod")
    PsyLauncherGiveItem("Brainer", "Global.Props.Brainer")
  end
end

function PsyLauncherTick()
  -- Multiplayer has its own rules, and the host sets them.
  if __psycoop_helpers_loaded or not Global or not Global.player or not Global.levelScript then
    return
  end
  PsyLauncherPlayer(Global.player)
  if PsyLauncherOn("unlock_powers") then
    PsyLauncherUnlockPowers(Global.levelScript)
  end
  if PsyLauncherOn("unlock_items") then
    PsyLauncherUnlockItems(Global.levelScript)
  end
  if PsyLauncherWantsEntities == nil then
    PsyLauncherWantsEntities = 0
    if PsyLauncherOn("peaceful_predators") or PsyLauncherOn("protect_animals") or PsyLauncherOn("fix_raz_lines") or
       PsyLauncherOn("fix_boyd_items") or PsyLauncherOn("fix_fred_props") or PsyLauncherOn("fix_cleaver_fire") then
      PsyLauncherWantsEntities = 1
    end
  end
  if PsyLauncherWantsEntities == 1 and foreach_entity then
    foreach_entity(PsyLauncherEntity, 1)
  end
end
