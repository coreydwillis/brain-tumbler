/*
 * Runs shared/tweaks/tweaks.lua in Lua 4.0 against stand-ins for the game's objects.
 * Started by scripts/test_tweaks.sh. No game files are needed.
 */
#include <stdio.h>
#include <stdlib.h>

#include "lua.h"
#include "lualib.h"

#include "../../native/shared/psytweaks.h"

static const char WORLD[] =
    "kMELEEIMMUNE_STANDARD = 1 kPSIBLASTIMMUNE_PASSTHROUGH = 2 kTKBEHAVIOR_NONE = 0 kFS_RESIST_NO_FX = 0\n"
    "log = {}\n"
    "function note(what) tinsert(log, what) end\n"
    "function SetPsiBlastAmmo(n) nativeAmmo = n end\n"
    "function expect(ok, what) if not ok then failures = (failures or 0) + 1 print('FAILED: ' .. what) end end\n"
    "function count(what) local n = 0 for i = 1, getn(log) do if log[i] == what then n = n + 1 end end return n end\n"
    "ents = {}\n"
    "function add(kind, e) e = e or {} e.Type = kind tinsert(ents, e) return e end\n"
    "function foreach_entity(fn, all) scans = (scans or 0) + 1 for i = 1, getn(ents) do fn(ents[i]) end end\n"
    "function die(self) note(self.Type .. ' died') end\n"
    "raz = {health = 12, TIMER_HEALTH_REGENERATION = '1012', stats = {dartLives = 2, maxLives = 5,\n"
    "  psiBlastAmmo = 3, psiBlastMaxAmmo = 30, confusionAmmo = 1, confusionMaxAmmo = 5}}\n"
    "function raz.adjustHealth(self, amount, quiet) self.health = self.health + amount return 1 end\n"
    "function raz.initializeHealthRegeneration(self) note('regen')\n"
    "  self.timersInUse = {} self.timersInUse[self.TIMER_HEALTH_REGENERATION] = 1 end\n"
    "Global = {player = raz, saved = {}, levelScript = {levelType = 'real', getLevelName = function() return 'CAMA' end,\n"
    "  enableAppropriatePowers = die}}\n"
    "function Global.loadGlobal(self, name) return self.saved[name] end\n"
    "function Global.saveGlobal(self, name, value) self.saved[name] = value end\n"
    "kPOWER_ALL = -1 kPOWER_NONE = -2 kPOWER_PSIBLAST = 0 kPOWER_LEVITATION = 1 kPOWER_SHIELD = 2\n"
    "kQUICKPICK_TRIGR = 1 kQUICKPICK_WHITE = 2 kQUICKPICK_BLACK = 3 buttons = {kPOWER_NONE, 6, kPOWER_NONE}\n"
    "function EnablePower(p) if p == kPOWER_ALL then note('powers') end end\n"
    "function GetMappedPower(b) return buttons[b] end\n"
    "function MapPowerToButton(p, b) buttons[b] = p end\n"
    "function raz.restorePowerMappings(self) end\n"
    "inventory = {} inShop = {}\n"
    "function FindScriptObject(name) return inShop[name] end\n"
    "function SpawnScript(script, name) return {Name = name, Type = script} end\n"
    "function raz.isInInventory(self, name) if inventory[name] then return 1 end return 0 end\n"
    "function raz.addToInventory(self, item, select, quiet) expect(select == 0 and quiet == 1, 'items are added quietly')\n"
    "  inventory[item.Name] = item.Type note('got ' .. item.Name) end\n"
    "hunter = {rAlertTrigger = 1, killSelf = die, onNewMoveMelee = die, onPsiBlast = die, onConfusion = die, onCollideBallNMCollide = die}\n"
    "for i, name in {'isTargetVisible', 'shouldBeAwareOfTarget', 'checkMelee', 'checkRanged', 'checkChase', 'checkBeeLine'} do\n"
    "  hunter[name] = function() return 1 end end\n"
    "function hunt(kind) local e = {} for k, v in hunter do e[k] = v end return add(kind, e) end\n"
    "bear = hunt('global.enemies.Bear') bear.TKClaw = {deactivate = function() note('claw off') end}\n"
    "newBear = add('global.enemies.Bear', {killSelf = die})\n"
    "cougar = hunt('Global.Enemies.Cougar')\n"
    "squirrel = add('ca.characters.Squirrel', {onNewMoveMelee = die, onPsiBlast = die, Telekinesis = 9, firestartResistance = 2})\n"
    "bird = add('ca.characters.CuteBird', {onNewMoveMelee = die, onPsiBlast = die})\n"
    "gull = add('ca.characters.Seagull', {onNewMoveMelee = die, onPsiBlast = die})\n"
    "thief = add('ca.characters.ScavengerSquirrel', {onNewMoveMelee = die, onPsiBlast = die})\n"
    "censor = add('global.enemies.Censor', {onNewMoveMelee = die, killSelf = die, rAlertTrigger = 1})\n"
    "add('odd') ents[getn(ents)].Type = nil\n"
    "milkman = add('as.characters.Milkman', {tDefaultResponse = {\n"
    "  Activate = {tQuickActivateLines = {{line = 'a', ownerOverride = raz}, {line = 'b'}}},\n"
    "  Grouped = {tQuickActivateLines = {{{line = 'c'}, {line = 'd'}}, {'e'}}},\n"
    "  Scene = {tSequentialCutscenes = {}}}})\n"
    "fred = add('as.characters.AS_Fred', {insane = 1, isInsane = function(self) return self.insane end,\n"
    "  onFredPropActivate = die, crh = {chatterStart = function(self, a, b, c, filter) note(filter) end}})\n"
    "function rant(name) return {onShutUp = function() note(%name .. ' quiet') end, onRant = function() note(%name .. ' rants') end} end\n"
    "mindBoyd = add('mm.characters.Boyd', {tDefaultResponse = {HedgeClippers = {'reply'}}})\n"
    "boyd = add('as.characters.AS_Boyd', {rant = rant('boyd'), onItem = function(self, item) note('talk ' .. item) end,\n"
    "  handleItemResponse = function(self, item) note('reply ' .. item) end,\n"
    "  tDefaultResponse = {LilisBracelet = {tQuickActivateLines = {{{line = 'a'}, {line = 'b'}}}}}})\n"
    "function fire(name) return {stop = function(self) note(%name .. ' stop') end,\n"
    "  attach = function(self, to, bone, run) note(%name .. ' start') end} end\n"
    "butcher = add('mc.characters.Butcher', {turnCleaverFireOn = die, rLeftCleaverFire = fire('left'), rRtCleaverFire = fire('right')})\n";

static const char ALL_ON[] =
    "expect(raz.stats.dartLives == 5, 'lives are refilled')\n"
    "expect(raz.stats.psiBlastAmmo == 30 and nativeAmmo == 30, 'PSI Blast ammo is refilled')\n"
    "expect(raz.stats.confusionAmmo == 5, 'Confusion ammo is refilled')\n"
    "expect(count('regen') == 1, 'the health timer starts once')\n"
    "for i, e in {bear, cougar} do e:onNewMoveMelee() e:onPsiBlast() e:onConfusion() e:onCollideBallNMCollide()\n"
    "  for name, f in hunter do if strfind(name, '^check') or strfind(name, 'Target') then expect(e[name](e) == 0, name) end end\n"
    "  expect(e.bIsInvulnerable == 1 and e.Telekinesis == 0 and e:orientToTarget() == nil, e.Type) end\n"
    "expect(count('global.enemies.Bear died') == 0 and count('Global.Enemies.Cougar died') == 0, 'bears and cougars stay')\n"
    "expect(count('claw off') == 1 and not newBear.bIsInvulnerable, 'a bear is calmed once, after its setup')\n"
    "expect(not censor.bIsInvulnerable, 'other enemies are unchanged')\n"
    "for i, a in {squirrel, bird, gull} do a:onNewMoveMelee() a:onPsiBlast()\n"
    "  expect(a.ImmuneToMelee == 1 and a.ImmuneToPsiBlast == 2 and a.Telekinesis == 0 and a.firestartResistance == 0, a.Type) end\n"
    "expect(count('ca.characters.Squirrel died') == 0, 'squirrels are safe')\n"
    "thief:onNewMoveMelee() expect(count('ca.characters.ScavengerSquirrel died') == 1, 'the acorn squirrel is unchanged')\n"
    "local lines = milkman.tDefaultResponse.Activate.tQuickActivateLines\n"
    "expect(getn(lines) == 2 and lines[1][1].line == 'a' and lines[1][1].ownerOverride == raz and lines[2][1].line == 'b', 'lines are grouped once')\n"
    "lines = milkman.tDefaultResponse.Grouped.tQuickActivateLines\n"
    "expect(lines[1][2].line == 'd' and lines[2][1] == 'e', 'grouped lines are unchanged')\n"
    "expect(mindBoyd.tDefaultResponse.HedgeTrimmers[1] == 'reply', 'Boyd answers the hedge trimmers')\n"
    "boyd:onItem('Flowers') expect(count('talk Flowers') == 1 and count('boyd quiet') == 0, 'Boyd is unchanged for other items')\n"
    "boyd:onItem('LilisBracelet') expect(count('reply LilisBracelet') == 1 and count('talk LilisBracelet') == 0, 'Boyd answers the bracelet')\n"
    "expect(count('boyd quiet') == 1 and boyd.tDefaultResponse.LilisBracelet.tQuickActivateLines[1][2].callback == 'LineDone', 'Boyd stops ranting')\n"
    "boyd:onLineDone() expect(count('boyd rants') == 1, 'Boyd starts ranting again')\n"
    "expect(count('powers') == 0 and count('got Bacon') == 0, 'cheats stay off')\n"
    "fred:onFredPropActivate('gurneywheel') expect(count('ActivateGurneyWheelInsane') == 1, 'Fred answers')\n"
    "fred:onFredPropActivate('chair') fred.insane = 0 fred:onFredPropActivate('gnome')\n"
    "expect(count('ActivateGnomeInsane') == 0, 'cured Fred is quiet')\n"
    "butcher:turnCleaverFireOn(1) expect(count('left start') == 1 and count('right start') == 1, 'fire starts')\n"
    "butcher:turnCleaverFireOn(0) expect(count('left stop') == 1 and count('right stop') == 1 and count('left start') == 1, 'fire stops')\n";

static const char HALF[] =
    "raz:adjustHealth(-1) expect(raz.health == 12, 'first half point waits')\n"
    "raz:adjustHealth(-1) expect(raz.health == 11, 'second half point counts')\n"
    "raz:adjustHealth(-3) expect(raz.health == 10, 'half of three, rounded down')\n"
    "raz:adjustHealth(2) expect(raz.health == 12, 'healing is unchanged')\n"
    "expect(raz.stats.dartLives == 2 and count('regen') == 0 and not scans, 'other options stay off')\n";

static const char NONE[] =
    "raz:adjustHealth(-4) expect(raz.health == 12, 'no damage')\n"
    "raz:adjustHealth(-1) raz:adjustHealth(1) expect(raz.health == 13, 'healing still works')\n";

static const char HIGH_RANK[] =
    "raz.stats.psiBlastMaxAmmo = -1 raz.stats.psiBlastAmmo = -1 raz.stats.confusionMaxAmmo = -1 raz.stats.confusionAmmo = -1\n"
    "raz.timersInUse = {} raz.timersInUse['1012'] = 1\n";

static const char HIGH_RANK_CHECK[] =
    "expect(raz.stats.psiBlastAmmo == -1 and raz.stats.confusionAmmo == -1 and not nativeAmmo, 'native unlimited ammo is kept')\n"
    "expect(count('regen') == 0, 'the native health timer is kept')\n";

/* Every test runs three ticks first. Items wait for the fifth. */
static const char UNLOCK_BEFORE[] =
    "inShop.CobwebDuster = {} inventory.Bacon = 'mine' Global.saved.DreamFluffsInInv = 1\n";

static const char UNLOCK[] =
    "expect(count('powers') == 1, 'powers are unlocked once')\n"
    "expect(buttons[1] == kPOWER_PSIBLAST and buttons[2] == 6 and buttons[3] == kPOWER_SHIELD, 'only empty buttons are filled')\n"
    "Global.levelScript:enableAppropriatePowers() expect(count('powers') == 2, 'powers stay unlocked')\n"
    "expect(count('got SmellingSalts') == 0, 'items wait for the level')\n"
    "PsyLauncherTick() Global.levelScript.cutsceneScript = {cutscenePlaying = 1} PsyLauncherTick()\n"
    "expect(count('got SmellingSalts') == 0, 'items wait for a cutscene')\n"
    "Global.levelScript.cutsceneScript.cutscenePlaying = 0 PsyLauncherTick() PsyLauncherTick()\n"
    "expect(count('got SmellingSalts') == 1 and count('got DowsingRod') == 1 and count('got Brainer') == 1, 'items are given once')\n"
    "expect(count('got CobwebDuster') == 0, 'the shop keeps its duster')\n"
    "expect(count('got Bacon') == 0, 'items Raz has are kept')\n"
    "expect(inventory.LauncherDreamFluff2 and not inventory.LauncherDreamFluff3, 'dream fluffs are topped up to three')\n"
    "expect(Global.saved.bHasMentalMagnet == 1 and Global.saved.SeenDusterTutorial == 1, 'the magnet is given')\n"
    "expect(not Global.saved.bUsedAllPowersCheat, 'the powers are not saved')\n";

static const char MIND_BEFORE[] = "Global.levelScript.levelType = 'mental' raz.bTKMonsterActive = 1\n";

static const char MIND[] =
    "expect(count('powers') == 0, 'a giant Raz has no powers') PsyLauncherTick() PsyLauncherTick()\n"
    "expect(count('got Bacon') == 1 and count('got DowsingRod') == 0 and count('got Brainer') == 0, 'items for the real world wait')\n";

static const char ENEMIES_BEFORE[] =
    "GetPhysicsConstant = nil PHYSICS_GRAVITY = 1 PHYSICS_RUNJUMPUPVEL = 2 PHYSICS_PC_RUN = 3 PHYSICS_ENHANCED_GRAVITY = 4\n"
    "function GetPhysicsConstant(id) if id == 3 then return 600 end return 0 end\n"
    "physics = {} function SetPhysicsConstant(e, id, value) physics[id] = value end\n"
    "function SetPhysicsFlag(e, id, value) enhanced = value end\n"
    "function SetPlayerMovementScale(value) moves = value end\n"
    "function SetSkeletonScale(e, x, y, z) e.size = x end function SetScale() note('both sizes') end\n"
    "function SetEntityAnimSpeedScale(e, value) e.anim = value end\n"
    "boss = add('global.enemies.Tank', {Name = 'tank', HP = 5, maxHP = 10, speed = 4, modes = {a = {rTarget = 1, iChaseSpeedScale = 2}},\n"
    "  setHealthBar = function(self, hp, most) self.bar = hp .. '/' .. most end, takeDamage = function(self, n) self.HP = self.HP - n end})\n"
    "function hit(self) self.hits = (self.hits or 0) + 1 end\n"
    "censor.Name = 'censor' censor.rTarget = raz censor.stateName = 'AttackRaz' censor.setState = function(self, s) self.stateName = s end\n"
    "censor.onNewMoveMelee = hit bear.Name = 'bear' bear.rTarget = raz npc = add('ca.characters.Lili', {Name = 'Lili', rTarget = raz})\n";

static const char ENEMIES_CHECK[] =
    "expect(boss.maxHP == 20 and boss.HP == 10 and boss.bar == '10/20', 'boss health is doubled once')\n"
    "expect(boss.speed == 6 and boss.modes.a.iChaseSpeedScale == 3 and boss.anim == 1.5, 'boss speed is changed once')\n"
    "boss:takeDamage(3) expect(boss.HP == 7, 'damage to scaled health is unchanged')\n"
    "for i = 1, 4 do censor:onNewMoveMelee() end expect(censor.hits == 2, 'enemies without health take twice the hits')\n"
    "expect(not censor.rTarget and censor.stateName == 'Idle' and not boss.modes.a.rTarget, 'enemies leave Raz alone')\n"
    "expect(bear:checkMelee() == 0 and bear.rTarget == raz and not bear.bIsInvulnerable, 'a calm bear can be hurt')\n"
    "expect(npc.rTarget == raz and not npc.anim, 'friends are unchanged')\n"
    "raz:adjustHealth(-4) expect(raz.health == 12, 'nothing hurts Raz')\n"
    "expect(physics[1] == -750 and physics[2] == 637.5 and physics[3] == 1200 and enhanced == 0, 'gravity and speed')\n"
    "expect(moves == 2 and raz.anim == 2 and raz.size == 0.55 and count('both sizes') == 0, 'speed and size')\n";

static const char PUT_BACK[] =
    "expect(physics[1] == -750 and raz.size == 0.55 and boss.speed == 6, 'changed')\n"
    "PsyLauncherTweaks = '' PsyLauncherRun()\n"
    "expect(physics[1] == -1500 and physics[2] == 500 and physics[3] == 600 and enhanced == 1 and moves == 1, 'gravity and speed are put back')\n"
    "expect(raz.size == 1 and raz.anim == 1, 'size is put back')\n"
    "expect(boss.speed == 4 and boss.anim == 1 and boss.modes.a.iChaseSpeedScale == 2, 'enemy speed is put back')\n"
    "physics = {} raz.size = 9 PsyLauncherRun() expect(not physics[1] and raz.size == 9, 'and then left alone')\n";

static const char ONE_HIT[] =
    "raz:adjustHealth(-1) expect(raz.health < 0, 'one hit') raz.health = 1 raz:adjustHealth(1) expect(raz.health == 2, 'healing works')\n"
    "expect(not scans, 'enemies are not looked at')\n";

/* Multiplayer changes the list while a level runs. */
static const char CHANGE[] =
    "expect(squirrel.onPsiBlast == PsyLauncherIgnore and bear.bIsInvulnerable == 1, 'protected')\n"
    "function PsyLauncherBeforeChange(e) note('changing ' .. e.Type) end\n"
    "PsyLauncherTweaks = ',calm_predators,' PsyLauncherRun()\n"
    "expect(squirrel.onPsiBlast == die and squirrel.Telekinesis == 9 and not squirrel.ImmuneToMelee, 'a squirrel is put back')\n"
    "expect(not bear.bIsInvulnerable and bear.onPsiBlast == die and bear:checkMelee() == 0, 'a bear is calm but not safe')\n"
    "PsyLauncherTweaks = '' PsyLauncherRun() expect(bear:checkMelee() == 1, 'a bear is put back')\n"
    "expect(count('changing global.enemies.Bear') == 2, 'the other app hears about changes')\n"
    "PsyLauncherTweaks = ',fix_all,' PsyLauncherRun() expect(mindBoyd.tDefaultResponse.HedgeTrimmers, 'every fix')\n";

static const char MEAT_BEFORE[] =
    "function GetCurrentLevelName() return 'mctc' end\n"
    "function throw(speed) local k = Knife() k.velocity = speed or k.velocity return k end\n"
    "function Knife(Ob) return {Type = 'global.enemies.Knife', velocity = 2500, damageModifiers = 'soft'} end\n"
    "held = Knife() tinsert(ents, held)\n"
    "oly = add('mc.characters.KidCoach', {DEFAULT_MAX_HP = 60, MAX_HP = 60, hp = 30})\n"
    "later = add('mc.characters.KidCoach', {DEFAULT_MAX_HP = 60, MAX_HP = 28, hp = 28})\n"
    "function burn(self, who) if strfind(self.Name, 'FieryEmbrace') then return 'soft' end return 'hard' end\n"
    "flames = add('global.props.DamageTriggerVolume', {Name = 'FieryEmbrace3', damage = burn})\n"
    "other = add('global.props.DamageTriggerVolume', {Name = 'Spikes', damage = burn})\n"
    "function fallCross(self, a, b, c) if strupper(GetCurrentLevelName()) == 'MCTC' then return 'safe' end return 'kill' end\n"
    "function fallEnter(self, a, b) if strupper(GetCurrentLevelName()) == 'MCTC' then return 'safe' end return 'kill' end\n"
    "plane = add('global.props.DeathPlane', {onCrossedTriggerPlane = fallCross, onEnteredTriggerVolume = fallEnter})\n"
    "dad = add('mc.characters.EvilDad', {tPhase2Attacks = {{1}, {}, {3}}})\n";

static const char MEAT[] =
    "expect(oly.MAX_HP == 20 and oly.hp == 10 and oly.DEFAULT_MAX_HP == 20, 'Oly starts with 20 health')\n"
    "expect(later.MAX_HP == 28 and later.hp == 28, 'his health later on is unchanged')\n"
    "expect(held.velocity == 4000 and held.damageModifiers == '', 'a knife that is there')\n"
    "local new = throw() expect(new.velocity == 4000 and new.damageModifiers == '', 'a new knife')\n"
    "fast = throw(8000) tinsert(ents, fast) PsyLauncherRun() expect(fast.velocity == 8000, 'the Tunnel of Love is unchanged')\n"
    "expect(flames:damage(raz) == 'hard' and flames.Name == 'FieryEmbrace3' and other.damage == burn, 'fire knocks Raz back')\n"
    "expect(getn(dad.tPhase2Attacks[2]) == 1 and dad.tPhase2Attacks[2][1].xOrEnt == raz and dad.tPhase2Attacks[1][1] == 1, 'the second attack')\n"
    "expect(plane:onCrossedTriggerPlane(raz, 0, 0) == 'kill' and plane:onEnteredTriggerVolume(raz, 0) == 'kill', 'MCTC death plane kills Raz')\n"
    "expect(GetCurrentLevelName() == 'mctc', 'level name restored after death plane')\n"
    "PsyLauncherTweaks = '' PsyLauncherRun()\n"
    "expect(oly.MAX_HP == 60 and oly.hp == 30 and oly.DEFAULT_MAX_HP == 60, 'Oly is put back')\n"
    "expect(held.velocity == 2500 and held.damageModifiers == 'soft' and throw().velocity == 2500 and fast.velocity == 8000, 'knives are put back')\n"
    "expect(flames:damage(raz) == 'soft' and getn(dad.tPhase2Attacks[2]) == 0, 'fire and attacks are put back')\n"
    "expect(plane:onCrossedTriggerPlane(raz, 0, 0) == 'safe' and plane:onEnteredTriggerVolume(raz, 0) == 'safe', 'MCTC death plane is put back')\n";

static const char WATER_BEFORE[] =
    "function GetCurrentLevelName() return 'MCBB' end\n"
    "water = add('mc.props.RisingWater', {y = 100, increment = 5, iGrabbedY = 100})\n"
    "water.getPosition = function(self) return 1, self.y, 2 end\n"
    "water.setPosition = function(self, x, y, z) self.y = y end\n"
    "water.stateMoving = function(self) if self.y + self.increment < 35048.605 then self.y = self.y + self.increment end end\n"
    "water.listenerWaterCurseDropAtBeach = function(self) self.y = min(500, self.iGrabbedY) end\n"
    "Global.levelScript.setUDRLCam = function(self, on) cameraMode = on end\n";

static const char WATER_CHECK[] =
    "water:stateMoving() expect(water.y == 105, 'water rises below the new cap')\n"
    "water.y = 35050 water:stateMoving() expect(water.y == 35055, 'water continues above the new cap')\n"
    "water.y = 35045 water:stateMoving() expect(water.y == 35050, 'water crosses the new cap once')\n"
    "water:listenerWaterCurseDropAtBeach() expect(water.y == 500 and water.iGrabbedY == 100, 'beach drop does not cap water')\n"
    "Global.levelScript:setUDRLCam(1) expect(cameraMode == 0, 'burning climb stays on the player')\n"
    "PsyLauncherTweaks = '' PsyLauncherRun()\n"
    "water.y = 100 water:stateMoving() expect(water.y == 105, 'normal water is restored')\n"
    "water.y = 35050 water:stateMoving() expect(water.y == 35050, 'normal cap is restored')\n"
    "water:listenerWaterCurseDropAtBeach() expect(water.y == 100, 'normal beach cap is restored')\n"
    "Global.levelScript:setUDRLCam(1) expect(cameraMode == 1, 'normal camera is restored')\n";

static const char MULTIPLAYER_CHECK[] =
    "expect(raz.stats.dartLives == 2 and getn(log) == 0 and not scans, 'multiplayer is left alone')\n";

static const char SHAKE_API[] =
    "shake = 1 function GetCameraShakeEnable() return shake end\n"
    "function SetCameraShakeEnable(on) shake = on end\n";

static const char AMBIENT_API[] =
    "clock = 0 calls = 0 function GetGameTimeSecs() return clock end\n"
    "function SoundVolumeCategory(category, volume, time) "
    "expect(category == 6 and time == 0, 'ambient category only') "
    "calls = calls + 1 ambient = volume end\n";

static const char AMBIENT_CHECK[] =
    "expect(calls == 1 and ambient == 0.5, 'ambient set once')\n"
    "clock = 0.5 PsyLauncherRun() expect(calls == 1, 'no unnecessary updates')\n"
    "clock = 1 PsyLauncherRun() expect(calls == 2, 'ambient reapplied after effects change')\n"
    "PsyLauncherTweaks = '' clock = 2 PsyLauncherRun() expect(calls == 2, 'default leaves game alone')\n";

static const char SHAKE_CHECK[] =
    "expect(shake == 0, 'camera shake disabled')\n"
    "shake = 1 PsyLauncherRun() expect(shake == 0, 'game reset is suppressed')\n"
    "PsyLauncherTweaks = '' PsyLauncherRun() expect(shake == 1, 'original setting restored')\n"
    "shake = 0 PsyLauncherTweaks = ',disable_camera_shake,' PsyLauncherRun()\n"
    "PsyLauncherTweaks = '' PsyLauncherRun() expect(shake == 0, 'originally disabled stays disabled')\n";

static const char SHAKE_SCALE_API[] =
    "shake = 1 shakeLog = {}\n"
    "function GetCameraShakeEnable() return shake end\n"
    "function SetCameraShakeEnable(on) shake = on end\n"
    "function CameraStartShakeRandom(s, p, ph, x, y, z) shakeLog.r = {s, p, ph, x, y, z} end\n"
    "function CameraStartShakePeriodic(s, a, b, x, y, z, p) shakeLog.p = {s, a, b, x, y, z, p} end\n"
    "function CameraStartShakeDriven(v) shakeLog.d = v end\n"
    "function SetCameraShakeRandom(v) shakeLog.sr = v end\n"
    "function SetCameraShakePeriodic(v) shakeLog.sp = v end\n";

static const char SHAKE_SCALE_CHECK[] =
    "expect(shake == 1, '50% keeps shake enabled')\n"
    "CameraStartShakeRandom(2, 3, 4, 10, 20, 30)\n"
    "expect(shakeLog.r[1] == 2 and shakeLog.r[4] == 5 and shakeLog.r[5] == 10 and shakeLog.r[6] == 15, 'random scaled')\n"
    "CameraStartShakePeriodic(2, 1, 0, 8, 6, 4, 5)\n"
    "expect(shakeLog.p[4] == 4 and shakeLog.p[5] == 3 and shakeLog.p[6] == 2 and shakeLog.p[7] == 5, 'periodic scaled')\n"
    "CameraStartShakeDriven(6) expect(shakeLog.d == 3, 'driven scaled')\n"
    "SetCameraShakeRandom(4) expect(shakeLog.sr == 2, 'set random scaled')\n"
    "SetCameraShakePeriodic(8) expect(shakeLog.sp == 4, 'set periodic scaled')\n"
    "shakeLog = {} PsyLauncherTweaks = ',camera_shake_0,' PsyLauncherRun()\n"
    "expect(shake == 0, '0% disables engine shake')\n"
    "CameraStartShakeRandom(2, 3, 4, 10, 20, 30) CameraStartShakeDriven(6)\n"
    "expect(not shakeLog.r and not shakeLog.d, '0% suppresses start shakes')\n"
    "SetCameraShakeRandom(4) SetCameraShakePeriodic(8)\n"
    "expect(shakeLog.sr == 0 and shakeLog.sp == 0, '0% zeroes continuous shakes')\n"
    "PsyLauncherTweaks = '' PsyLauncherRun() expect(shake == 1, 'default restores shake')\n"
    "CameraStartShakeRandom(2, 3, 4, 10, 20, 30)\n"
    "expect(shakeLog.r[4] == 10 and shakeLog.r[5] == 20 and shakeLog.r[6] == 30, 'default passes full shake')\n";

static const char NARRATIVE_API[] =
    "hit = add('global.enemies.Tank', {Name = 'c', maxHP = 20, HP = 20, "
    "  takeDamage = function(self, n) self.HP = self.HP - n end, "
    "  setHealthBar = function(self, hp, mx) self.bar = {hp, mx} end})\n"
    "counter = add('global.enemies.Censor', {Name = 'k', hits = 0, "
    "  onPsiBlast = function(self) self.hits = self.hits + 1 end})\n";

static const char NARRATIVE_CHECK[] =
    "expect(hit.maxHP == 10 and hit.HP == 10, 'narrative combat halves enemy maxHP')\n"
    "hit:takeDamage(2) expect(hit.HP == 6, 'narrative combat doubles player damage on Lua-health enemy')\n"
    "counter:onPsiBlast() expect(counter.hits == 4, 'narrative combat scales hit-counter enemy (2x dmg / 0.5x HP)')\n";

static const char START_CAMERA_API[] =
    "kCAMERA_CHASE = 7 cameraCalls = 0 function SetCamera(mode) "
    "expect(mode == kCAMERA_CHASE, 'chase camera') cameraCalls = cameraCalls + 1 end\n"
    "Global.levelScript = {DoorClosedIdleAnim = {}, bStartPressed = 0, bDiableTriggers = 1}\n";

static const char START_CAMERA_CHECK[] =
    "expect(cameraCalls == 0, 'opening walk is not interrupted')\n"
    "Global.levelScript.bStartPressed = 1 PsyLauncherRun() expect(cameraCalls == 0, 'triggers still disabled')\n"
    "Global.levelScript.bDiableTriggers = 0 PsyLauncherRun() expect(cameraCalls == 1, 'camera reset after walk')\n"
    "PsyLauncherRun() expect(cameraCalls == 1, 'camera reset only once')\n"
    "Global.levelScript = {} PsyLauncherRun() expect(cameraCalls == 1, 'other levels untouched')\n"
    "Global.levelScript = {DoorClosedIdleAnim = {}, bStartPressed = 1} PsyLauncherRun() "
    "expect(cameraCalls == 2, 'new menu reset')\n";

static int g_failures = 0;

static void must(lua_State *L, const char *code) {
    if (lua_dostring(L, code) != 0) {
        g_failures++;
        printf("FAILED: script error\n");
    }
}

/* How many times the museum's script won't load */
static int g_museum_fails = 0;

static int run_lua(void *L, const char *code) {
    if (code == PSY_MUSEUM_LUA && g_museum_fails > 0) {
        g_museum_fails--;
        return 1;
    }
    return lua_dostring((lua_State *)L, code);
}

/* One frame with multiplayer on. The script stays out of it. */
static void multiplayer_starts(const char *state) {
    static const PsyLua api = {
        (int (*)(void *))lua_gettop, (void (*)(void *, int))lua_settop,
        (void (*)(void *, const char *))lua_getglobal, (int (*)(void *, int))lua_type,
        run_lua,
    };
    lua_State *L = lua_open(0);
    must(L, "Global = {}");
    must(L, state);
    setenv("BRAIN_TUMBLER_MULTIPLAYER", "1", 1);
    if (psytweaks_run(&api, L) != 0 || psytweaks_has(&api, L, "PsyLauncherTick") || lua_gettop(L) != 0) {
        g_failures++;
        printf("FAILED: single player's script ran in multiplayer\n");
    }
    unsetenv("BRAIN_TUMBLER_MULTIPLAYER");
    lua_close(L);
}

/* Up to two pieces of Lua run in the game's stand-in before the first tick. */
static void run(const char *name, const char *first, const char *second, const char *check) {
    static const PsyLua api = {
        (int (*)(void *))lua_gettop, (void (*)(void *, int))lua_settop,
        (void (*)(void *, const char *))lua_getglobal, (int (*)(void *, int))lua_type,
        run_lua,
    };
    lua_State *L = lua_open(0);
    int i, top;
    printf("%s\n", name);
    lua_baselibopen(L);
    lua_strlibopen(L);
    lua_mathlibopen(L);
    top = lua_gettop(L);
    if (psytweaks_run(&api, L) != 0) {
        g_failures++;
        printf("FAILED: ran before the game was ready\n");
    }
    must(L, WORLD);
    if (first) must(L, first);
    if (second) must(L, second);
    for (i = 0; i < 3; i++) {
        if (psytweaks_run(&api, L) != 1) {
            g_failures++;
            printf("FAILED: tick\n");
        }
    }
    must(L, check);
    /* The library looks at the script again after a tick */
    if (psytweaks_enabled() && psytweaks_run(&api, L) != 1) {
        g_failures++;
        printf("FAILED: last tick\n");
    }
    if (lua_gettop(L) != top) {
        g_failures++;
        printf("FAILED: Lua stack changed\n");
    }
    lua_getglobal(L, "failures");
    if (lua_type(L, -1) != LUA_TNIL) g_failures += (int)lua_tonumber(L, -1);
    lua_close(L);
}

static void scenario_with(const char *name, const char *tweaks, const char *before, const char *more, const char *check) {
    psytweaks_configure(tweaks);
    run(name, before, more, check);
}

static void scenario(const char *name, const char *tweaks, const char *before, const char *check) {
    scenario_with(name, tweaks, before, NULL, check);
}

/* The next level in the same run of the game: Lua starts over, and the library doesn't. */
static void scenario_next(const char *name, const char *before, const char *more, const char *check) {
    run(name, before, more, check);
}

/* Holding the way out: a second counts, once, and a long frame doesn't */
static void test_held(void) {
    static const struct { int down; double at; int leaves; } frames[] = {
        {0, 1.0, 0}, {1, 1.1, 0}, {1, 1.5, 0}, {1, 1.9, 0}, {0, 2.0, 0}, {1, 2.1, 0}, {1, 2.5, 0}, {1, 3.0, 0}, {1, 3.2, 1},
        {1, 3.6, 0}, {1, 4.1, 0}, {1, 4.5, 0}, {0, 4.6, 0}, {1, 4.7, 0}, {1, 9.0, 0}, {1, 9.4, 0}, {1, 9.8, 0}, {1, 10.1, 1},
    };
    int i;
    for (i = 0; i < (int)(sizeof(frames) / sizeof(frames[0])); i++) {
        if (psytweaks_held(frames[i].down, frames[i].at) != frames[i].leaves) {
            g_failures++;
            printf("FAILED: holding the way out, frame %d\n", i);
        }
    }
    if (!g_psy_leave) g_failures++;
    g_psy_leave = 0;
}

static int g_allowed = 0, g_started = 0;

static void level_changed(const char *what, int saving) {
    g_allowed += saving;
    g_started += strcmp(what, "the level started") == 0;
}

/* Starts the game over, with saving off for a visit. */
static void visit(void) {
    g_psy_saves_blocked = 1;
    g_psy_level_reached = 0;
    g_psy_level_changed = level_changed;
    g_allowed = g_started = 0;
}

/* Whether saving is still off, how often it was turned on, which options are left, and whether the level started */
static void expect_visit(const char *name, int blocked, int times, const char *tweaks, int started) {
    if (g_psy_saves_blocked != blocked || g_allowed != times || g_started != started || strcmp(g_psy_tweaks, tweaks) != 0) {
        g_failures++;
        printf("FAILED: after %s: blocked %d, allowed %d, tweaks %s, started %d\n", name, g_psy_saves_blocked, g_allowed,
               g_psy_tweaks, g_started);
    }
}

static const char CUT_BEFORE[] =
    "level = 'STMU' function GetCurrentLevelName() return level end\n"
    "function LoadNewLevel(name) note('load ' .. name) end\n"
    "function ReturnToStartMenu() note('to menu') end\n"
    "function Global.prepareNewGame(self) self.saved = {} raz.stats.dartLives = 2 note('new game') end\n"
    "function ticks(n) for i = 1, n do PsyLauncherTick() end end\n";

/* The start menu's text and doors */
static const char TEXT[] =
    "function DisplayText(text, x, y, ...) note('text') shown = text return 7 end\n"
    "function RemoveText(id) expect(id == 7, 'its own text') note('text gone') shown = nil end\n"
    "Global.levelScript.onItemSelected = function(self, item) note('picked ' .. item) end\n";
#define TEXT_CHECK \
    "expect(count('text') == 1, 'said once')\n" \
    "Global.levelScript:onItemSelected(2) expect(not shown and count('text gone') == 1 and count('picked 2') == 1, 'a door takes it away and still opens')\n" \
    "Global.levelScript:onItemSelected(4) ticks(5) expect(count('text') == 1 and count('text gone') == 1 and count('picked 4') == 1, 'and it stays away')\n"

/* The game's speech bubble: a line stays until Jump is pressed, and a new one is ignored while one is up.
 * The lodge has a roof at 900 and beams at 400 to 440: two along x, one along z. A shelf at the same height has
 * another right over it, one board is higher than the beams, and one is behind the wall. */
#define MUSEUM_GAME \
    "level = 'STMU' function GetCurrentLevelName() return level end\n" \
    "function LoadNewLevel(name) note('load ' .. name) end\n" \
    "function ReturnToStartMenu() note('to menu') end\n" \
    "function Global.prepareNewGame(self) self.saved = {} note('new game') end\n" \
    "function Global.save(self, key, value, group) note(key .. ' ' .. value .. ' ' .. group) end\n" \
    "function ticks(n) for i = 1, n do PsyLauncherTick() end end\n" \
    "px, py, pz = 10, 20, 30 function raz.getPosition(self) return px, py, pz end\n" \
    "stands = {} made = 0 labels = 0 function DisplayText3() labels = labels + 1 end\n" \
    "bubble = nil bubbles = 0 away = 0\n" \
    "function sayLine(self, text) if not bubble then bubble = text speaker = self bubbles = bubbles + 1 end end\n" \
    "function RemoveSayline() bubble = nil end function IsSaylineDone(self) if bubble and speaker == self then return 0 end return 1 end\n" \
    "function GetPlayerDist() return away end\n" \
    "function setState(self, name) if name then talks = talks or {} talks[self] = name else self.ended = 1 end end\n" \
    "function SpawnScript(kind, name, vars) local e = {Name = name, vars = vars, sayLine = sayLine, setState = setState}\n" \
    "  e.setOrientation = function(self, x, y, z) self.facing = y end\n" \
    "  e.setPosition = function(self, x, y, z) self.x = x self.y = y self.z = z end stands[name] = e made = made + 1 return e end\n" \
    "function DeletePrintMessages() note('messages gone') end\n" \
    "messages = {} function PrintMessage(text, wait, seconds) tinsert(messages, text) expect(wait == 0 and seconds > 0, 'the message lets the game go on') end\n" \
    "function hold() PsyLauncherKey = 1 PsyLauncherTick() PsyLauncherKey = nil end\n" \
    "Global.cutsceneScript = {runCutscene = function() note('scene') end}\n" \
    "function gone(self) inShop[self.Name] = nil end\n" \
    "inShop.Ford = {Name = 'Ford', killSelf = gone, shutUp = function() note('quiet') end}\n" \
    "inShop.CALItoCAMA1 = {disable = function() note('exit off') end, setState = function() end}\n" \
    "function arrive(name) level = name PsyMuseumBuilt = nil PsyMuseumTicks = nil PsyLauncherTick() end\n" \
    "boxes = {{5000, 8300, -20, 0, -9200, -6000}, {5000, 8300, 900, 920, -9200, -6000},\n" \
    "  {5000, 8200, 400, 440, -8745, -8675}, {5000, 8200, 400, 440, -6830, -6770}, {6575, 6633, 400, 440, -9200, -6000},\n" \
    "  {5000, 5200, 400, 440, -7600, -7200}, {5000, 5200, 570, 610, -7600, -7200}, {5600, 5800, 640, 680, -8000, -7800},\n" \
    "  {8200, 8220, -20, 920, -9200, -6000}, {8240, 8300, 400, 440, -9200, -6000}}\n" \
    "function CheckForCollision(x1, y1, z1, x2, y2, z2) local best, ny\n" \
    "  for i = 1, getn(boxes) do local b = boxes[i]\n" \
    "    if x1 == x2 and z1 == z2 then\n" \
    "      if x1 >= b[1] and x1 <= b[2] and z1 >= b[5] and z1 <= b[6] then\n" \
    "        if y2 > y1 and b[3] >= y1 and b[3] <= y2 and (not best or b[3] < best) then best, ny = b[3], -1 end\n" \
    "        if y2 < y1 and b[4] <= y1 and b[4] >= y2 and (not best or b[4] > best) then best, ny = b[4], 1 end end\n" \
    "    elseif y1 >= b[3] and y1 <= b[4] and crosses(b, x1, z1, x2, z2) then return 1, 0, y1, 0, 1, 0, 0 end end\n" \
    "  if best then return 1, x1, best, z1, 0, ny, 0 end return 0, 0, 0, 0, 0, 0, 0 end\n" \
    "function crosses(b, x1, z1, x2, z2) local from, to = 0, 1\n" \
    "  for i, side in {{x1, x2 - x1, b[1], b[2]}, {z1, z2 - z1, b[5], b[6]}} do local at, d = side[1], side[2]\n" \
    "    if d == 0 then if at < side[3] or at > side[4] then return end\n" \
    "    else local p, q = (side[3] - at) / d, (side[4] - at) / d from = max(from, min(p, q)) to = min(to, max(p, q)) end end\n" \
    "  return from <= to end\n"

/* The start menu, with the game's four doors. Each visit has a new level script. */
#define DOOR_GAME MUSEUM_GAME \
    "function openfile() end PHYSICS_COLLIDEE = 1 function SetPhysicsFlag() end\n" \
    "spheres = 0 language = 1 function SetEntityCollideSphere() spheres = spheres + 1 end function GetLanguage() return language end\n" \
    "Global.StringTable = {Global = {}}\n" \
    "function SetEntityAlpha(e, a) e.alpha = a end\n" \
    "function light() return {x = 0, alpha = 0, setOrientation = function() end, setPosition = function(self, x) self.x = x end} end\n" \
    "function menu() Global.levelScript = {bDiableTriggers = 1, DoorClosedIdleAnim = {1, 2, 3, 4}, DoorOpenAnim = {1, 2, 3, 4},\n" \
    "  DoorCrackedAnim = {1, 2, 3, 4}, DoorCrackedIdleAnim = {1, 2, 3, 4}, DoorLight = {1, 2, 3, 4}, Doors = {},\n" \
    "  DoorJamLight = {1, 2, light()}, DoorRimLight = {1, 2, light()}, kMAXOPACITY = 0.2,\n" \
    "  onItemSelected = function(self) picked = self.currentDoor end, setState = function(self, name) self.state = name end} end\n" \
    "menu() doors = 0 addStand = SpawnScript function SetBaseTexture() end\n" \
    "function SpawnScript(kind, name, vars) local e = addStand(kind, name, vars)\n" \
    "  if name == 'PsyMuseumMenuDoor' then doors = doors + 1 e.setState = function(self, state) self.state = state end end return e end\n"

static const char MUSEUM_BEFORE[] = MUSEUM_GAME;
static const char DOOR_BEFORE[] = DOOR_GAME;
static const char DOOR_BEFORE_MULTIPLAYER[] = DOOR_GAME "__psycoop_helpers_loaded = 1\n";
static const char DOOR_ENTER[] = DOOR_GAME "PsyMuseumEntering = 1\n";

static int g_switches = 0;
static void switch_saves(int blocked) { g_switches++; (void)blocked; }

/* How often saving was switched, and whether it's off */
static void expect_switches(const char *name, int times, int blocked) {
    if (g_switches != times || g_psy_saves_blocked != blocked) {
        g_failures++;
        printf("FAILED: after %s: switched %d, blocked %d\n", name, g_switches, g_psy_saves_blocked);
    }
}

/* The museum from the start menu's door. The scenario's three runs come before the check, which goes on by hand,
 * with the library's part of each run in tick(). */
static const char DOOR_CHECK[] =
    "function tick() PsyLauncherTick() PsyLauncherSavesBlocked = PsyMuseumBlockSaves end\n"
    "function arrive(name) level = name if name == 'STMU' then menu() end tick() end\n"
    "expect(doors == 1 and getn(log) == 0 and not PsyLauncherSavesBlocked, 'the menu has its door, and saving works')\n"
    "local ls = Global.levelScript expect(ls.Doors[5] and stands.PsyMuseumMenuDoor.state == 'PsyMuseumWatch', 'the door waits for Raz')\n"
    "for i = 1, 4 do ls.currentDoor = i ls:onItemSelected() expect(picked == i and not ls.state, 'the game has its own doors') end\n"
    "ls.currentDoor = 5 ls:onItemSelected() expect(picked == 4 and ls.state == 'PsyMuseumEnter', 'the museum has its own')\n"
    "PsyMuseumEntering = 1 tick() expect(PsyLauncherSavesBlocked and count('load CALI') == 0, 'saving goes off first')\n"
    "tick() expect(count('load CALI') == 1 and Global.saved.Global.PsyLauncherVisit, 'then the museum loads')\n"
    "arrive('CALI') expect(labels == 6 and PsyLauncherSavesBlocked and not PsyMuseumEntering, 'the museum is there')\n"
    "stands.PsyMuseumDoor:onItem('') expect(talks[stands.PsyMuseumDoor] == 'Talk' and strfind(stands.PsyMuseumDoor.PsyMuseumPages[2], 'disc image'), 'its door is closed without the PS2 levels')\n"
    "for i = 1, 15 do tick() end expect(PsyMuseumHidden and stands.PsyMuseumClimb, 'it has its secrets')\n"
    "level = '' PsyMuseumBlockSaves = nil tick() expect(not PsyMuseumEntering and PsyLauncherSavesBlocked, 'nothing happens between levels')\n"
    "arrive('STMU') expect(not PsyLauncherSavesBlocked and not Global.saved.Global, 'saving works at the menu again, with nothing left for a save')\n"
    "tick() tick() expect(doors == 2 and count('load CALI') == 1, 'the menu stays, with one door')\n"
    "PsyMuseumEntering = 1 tick() tick() tick() tick() tick() tick() arrive('CALI')\n"
    "expect(labels == 12 and PsyLauncherSavesBlocked, 'it can be visited again')\n"
    "Global.saved = {Global = {}} level = 'CALI' inShop.Ford = {Name = 'Ford', killSelf = gone} tick()\n"
    "expect(not PsyLauncherSavesBlocked and inShop.Ford, 'a story loaded from the journal saves, and keeps its lodge')\n"
    "function openfile(name) if name == 'Resources/WorkResource/MacLevelPackFiles/ACTIONLAND.ppf' then return 1 end end function closefile() end Global.saved.Global.PsyLauncherVisit = 1\n"
    "arrive('ACTI') expect(stands.PsyMuseumReturn and PsyLauncherSavesBlocked, 'ActionLand is part of it')\n"
    "arrive('NILA') expect(PsyLauncherSavesBlocked and not PsyMuseumEntering, 'and so are the levels of the secrets')\n"
    "arrive('CAMA') expect(PsyLauncherSavesBlocked and PsyMuseumEntering, 'any other level leads back to the museum')\n";

/* The lodge won't load, from the start menu and from a level that isn't part of the museum */
static const char DOOR_FAILS[] =
    "function tick() PsyLauncherTick() PsyLauncherSavesBlocked = PsyMuseumBlockSaves end\n"
    "function ticks(n) for i = 1, n do tick() end end\n"
    "PsyMuseumEntering = 1 ticks(27) expect(count('load CALI') == 6 and count('to menu') == 0 and PsyLauncherSavesBlocked, 'six tries')\n"
    "ticks(10) expect(count('load CALI') == 6 and count('to menu') == 1, 'then the start menu starts over, once')\n"
    "expect(not PsyMuseumEntering and not PsyLauncherSavesBlocked and not Global.saved.Global, 'with saving on, and nothing left for a save')\n"
    "Global.saved = {Global = {PsyLauncherVisit = 1}} level = 'CAMA' ticks(40)\n"
    "expect(count('load CALI') == 12 and count('to menu') > 1 and PsyLauncherSavesBlocked, 'the same from another level')\n"
    "local before = count('to menu') level = 'STMU' menu() ticks(10)\n"
    "expect(count('to menu') == before and not PsyMuseumEntering and not PsyLauncherSavesBlocked and doors == 2, 'and the menu stays')\n";

/* Lua 4.0's coroutines are the game's own, so a talk runs here from start to end, and Yield plays the player. */
static const char TALK[] =
    "function Yield() steps = (steps or 0) + 1 expect(steps < 500, 'a talk ends') if steps >= 500 then PsyMuseumTalking = nil bubble = nil end\n"
    "  if bubble then if seen[getn(seen)] ~= bubble then tinsert(seen, bubble) tinsert(hints, speaker.proximityLine) return end press() end end\n"
    "function talk(e, how) seen, hints, steps, press, talks, e.ended = {}, {}, 0, how, {}, nil e:onItem('')\n"
    "  expect(talks[e] == 'Talk', 'the talk starts') if talks[e] then e:stateTalk() end\n"
    "  expect(e.ended == 1 and not PsyMuseumTalking and not bubble, 'the talk is over') return getn(seen) end\n"
    "function jump() RemoveSayline() end function use() speaker:onItem('') end function leave() away = 900 end\n";

int main(void) {
    static const char all[] =
        "peaceful_predators,protect_animals,unlimited_lives,unlimited_ammo,regenerate_health,"
        "fix_raz_lines,fix_boyd_items,fix_fred_props,fix_cleaver_fire";

    /* Test the default without reading the developer's local preference. */
    setenv("XDG_CONFIG_HOME", "/nonexistent-brain-tumbler-test", 1);
    psytweaks_configure("");
    if (psytweaks_enabled()) g_failures++;
    psytweaks_configure("a\"b;\n");
    if (strcmp(g_psy_tweaks, ",ab,") != 0) g_failures++;
    psytweaks_configure("cut_level_actionland,ambient_volume_50");
    psytweaks_leave_level();
    if (!g_psy_ambient_only || strcmp(g_psy_tweaks, ",ambient_volume_50,") != 0) g_failures++;
    test_held();

    scenario("all options", all, NULL, ALL_ON);
    scenario("camera shake", "disable_camera_shake", SHAKE_API, SHAKE_CHECK);
    scenario("camera shake scale", "camera_shake_50", SHAKE_SCALE_API, SHAKE_SCALE_CHECK);
    scenario("narrative combat", "narrative_combat", NARRATIVE_API, NARRATIVE_CHECK);
    scenario("ambient volume", "ambient_volume_50", AMBIENT_API, AMBIENT_CHECK);
    scenario("start menu camera", "fix_start_camera", START_CAMERA_API, START_CAMERA_CHECK);
    scenario("start menu camera disabled", "", START_CAMERA_API,
             "Global.levelScript.bStartPressed = 1 Global.levelScript.bDiableTriggers = 0 PsyLauncherRun() "
             "expect(cameraCalls == 0, 'disabled fix leaves camera alone')\n");
    scenario("start menu camera with all fixes", "fix_all", START_CAMERA_API, START_CAMERA_CHECK);
    /* The engine keeps shake off while a new level replaces the Lua globals. */
    scenario("camera shake before level load", "disable_camera_shake", SHAKE_API,
             "expect(shake == 0, 'shake is suppressed before loading')\n");
    scenario_next("camera shake after level load", SHAKE_API, "shake = 0\n",
                  "expect(shake == 0, 'shake stays suppressed') "
                  "PsyLauncherTweaks = '' PsyLauncherRun() expect(shake == 1, 'original restored after loading')\n");
    scenario("half damage", "damage_50", NULL, HALF);
    scenario("no damage", "damage_0", NULL, NONE);
    scenario("high rank", all, HIGH_RANK, HIGH_RANK_CHECK);
    scenario("enemies and body", "peaceful_enemies,enemy_health_200,enemy_speed_150,gravity_50,player_speed_200,player_size_55",
             ENEMIES_BEFORE, ENEMIES_CHECK);
    scenario("one hit", "one_hit_ko", NULL, ONE_HIT);
    scenario("harder hits", "damage_150", NULL,
             "raz:adjustHealth(-1) raz:adjustHealth(-1) expect(raz.health == 9, 'one and a half each')\n");
    scenario("changes during a level", "peaceful_predators,protect_animals", NULL, CHANGE);
    scenario("body and enemies put back", "enemy_speed_150,gravity_50,player_speed_200,player_size_55", ENEMIES_BEFORE, PUT_BACK);
    scenario("original Meat Circus", "original_meat_circus", MEAT_BEFORE, MEAT);
    scenario("original Meat Circus water and camera", "original_meat_circus", WATER_BEFORE, WATER_CHECK);
    scenario("original Meat Circus elsewhere", "original_meat_circus", "function GetCurrentLevelName() return 'CAMA' end",
             "expect(not scans, 'other levels are not looked at')\n");
    scenario("unlocks", "unlock_powers,unlock_items", UNLOCK_BEFORE, UNLOCK);
    scenario("unlocks in a mind", "unlock_powers,unlock_items", MIND_BEFORE, MIND);
    scenario("multiplayer", "unlock_powers,unlock_items,unlimited_lives,protect_animals", "__psycoop_helpers_loaded = 1", MULTIPLAYER_CHECK);
    scenario("multiplayer stopped on the same menu", "shared_brain", "__psycoop_helpers_loaded = 1 BrainTumblerStopped = 1 ran = 0 function PsyMuseumTick() ran = 1 return 1 end",
             "function PsyMuseumTick() ran = 1 return 1 end PsyLauncherTick() expect(ran == 1, 'the launcher script runs again')\n");

    /* A leftover level starts only with saving off, and the player can leave it by the start menu */
    scenario("leftover level with saving on", "cut_level_test_cubegravity", CUT_BEFORE, "expect(count('new game') == 0, 'stays out')\n");
    visit();
    scenario("leftover level", "cut_level_test_cubegravity,unlimited_lives", CUT_BEFORE,
             "expect(count('load TEST_CUBEGRAVITY') == 1 and count('new game') == 1, 'one try in three seconds')\n"
             "expect(Global.saved.Global.bLoadedFromMainMenu == 1, 'loads like a new game')\n"
             "ticks(3) expect(count('load TEST_CUBEGRAVITY') == 2, 'tries again if the menu ignored it')\n"
             "level = 'TEST' ticks(12) expect(count('load TEST_CUBEGRAVITY') == 2 and count('to menu') == 0, 'stays in the level')\n"
             "expect(raz.stats.dartLives == 5, 'the options still work')\n"
             "PsyLauncherKey = 1 PsyLauncherTick() PsyLauncherTick() expect(count('to menu') == 1, 'holding the key goes to the start menu')\n"
             "Global.saved.Global.junk = 1 local games = count('new game') level = 'STMU' ticks(20)\n"
             "expect(count('load TEST_CUBEGRAVITY') == 2, 'the start menu stays')\n"
             "expect(count('new game') == games + 1 and not Global.saved.Global, 'nothing from the level is left for a save')\n"
             "expect(PsyLauncherLeft and PsyLauncherTweaks == ',unlimited_lives,', 'the options stay')\n");
    expect_visit("leaving", 0, 1, ",unlimited_lives,", 1);
    visit();
    scenario("leftover level before the game has any state", "cut_level_loar", CUT_BEFORE,
             "level = 'STMU' Global.saved = nil PsyLauncherWait = 1 PsyLauncherTick() expect(count('load LOAR') == 2, 'asks for the level')\n"
             "Global.saved = nil level = 'LOAR' PsyLauncherTick() Global.saved = nil level = 'STMU' PsyLauncherTick() expect(PsyLauncherLeft, 'and leaves')\n");
    visit();
    scenario("leftover level that won't load", "cut_level_loar", CUT_BEFORE,
             "ticks(40) expect(count('load LOAR') == 6 and PsyLauncherLeft and PsyLauncherTweaks == ',', 'gives up in the start menu')\n");
    expect_visit("giving up", 0, 1, "", 0);
    visit();
    scenario_with("telling the player that it won't load", "cut_level_loar,unlimited_lives", CUT_BEFORE, TEXT,
                  "ticks(20) expect(not shown, 'nothing while it still tries') ticks(20)\n"
                  "expect(shown and strfind(shown, \"didn't load\", 1, 1), 'the player is told')\n" TEXT_CHECK);
    g_psy_saves_blocked = 0;
    scenario_with("telling the player that saving can't be turned off", "cut_level_loar", CUT_BEFORE, TEXT,
                  "expect(shown and strfind(shown, 'saves safe', 1, 1), 'the player is told')\n" TEXT_CHECK);
    scenario_with("the same for the museum", "cut_level_museum", CUT_BEFORE, TEXT,
                  "expect(shown and strfind(shown, 'saves safe', 1, 1), 'the player is told')\n" TEXT_CHECK);
    visit();
    scenario("leftover level started from a story", "cut_level_loar", CUT_BEFORE,
             "level = 'CAMA' ticks(40) expect(count('to menu') > 0 and not PsyLauncherLeft, 'saving stays off outside the start menu')\n");
    expect_visit("a story", 1, 0, ",cut_level_loar,", 0);
    /* Loading a level clears Lua, so the library remembers that the player was there */
    visit();
    scenario("in the leftover level", "cut_level_loar", "level = 'LOAR' function GetCurrentLevelName() return level end",
             "expect(PsyLauncherReached == 1 and Global.saved.Global.PsyLauncherVisit == 1, 'is there')\n");
    expect_visit("being there", 1, 0, ",cut_level_loar,", 1);
    g_psy_leave = 1;
    scenario_next("then the way out", CUT_BEFORE, "level = 'LOAR'",
                  "expect(count('to menu') == 1 and not PsyLauncherKey, 'the library passes the key on, once')\n");
    if (g_psy_leave) g_failures++;
    scenario_next("then a way out of it", CUT_BEFORE, "level = 'CASA' ",
                  "expect(count('to menu') == 1 and count('load LOAR') == 0 and not PsyLauncherLeft, 'any other level leads to the start menu')\n");
    expect_visit("another level", 1, 0, ",cut_level_loar,", 1);
    scenario_next("then the start menu", CUT_BEFORE, "",
                  "expect(count('load LOAR') == 0 and count('new game') == 0 and PsyLauncherLeft, 'a save loaded or started since is left as it is')\n");
    expect_visit("the start menu", 0, 1, "", 1);
    psytweaks_configure("cut_level_loar");
    psytweaks_leave_level();
    if (psytweaks_enabled()) g_failures++;

    /* The museum opens in the lodge, and its doors need the PS2 levels */
    visit();
    scenario_with("museum", "cut_level_museum", MUSEUM_BEFORE, TALK,
             "expect(count('load CALI') == 1, 'one try in three seconds')\n"
             "for i = 1, 3 do PsyLauncherTick() end expect(count('load CALI') == 2, 'tries again if the menu ignored it')\n"
             "arrive('CALI') PsyLauncherTick()\n"
             "expect(labels == 6 and not inShop.Ford and count('exit off') == 1, 'the lodge is cleared once and has its stands')\n"
             "Global.cutsceneScript:runCutscene() expect(count('scene') == 0, 'scenes are off')\n"
             "for i, list in {PsyMuseumStands, PsyMuseumSecrets} do for j, s in list do for k, text in s.pages or {} do\n"
             "  expect(strlen(text) <= 170 and not strfind(text, '/', 1, 1), 'a page fits: ' .. s.name) end end end\n"
             "local s = stands.PsyMuseumVersions\n"
             "expect(talk(s, jump) == 4 and s.proximityLine == 'Read about Versions', 'one talk has every page')\n"
             "expect(seen[1] == PsyMuseumStands[1].pages[1] and seen[4] == PsyMuseumStands[1].pages[4], 'in order')\n"
             "expect(hints[1] == 'Go on' and hints[4] == 'Finish', 'the prompt says what the button does')\n"
             "expect(talk(s, use) == 4 and count('Talk') == 0, 'the Use button goes on too')\n"
             "expect(talk(s, leave) == 1, 'walking away ends it') away = 0\n"
             "expect(talk(s, function() stands.PsyMuseumFeb2005:onItem('') end) == 1, 'another stand ends it')\n"
             "expect(talks[stands.PsyMuseumFeb2005] == 'Talk', 'and starts its own')\n"
             "bubble = 'an older line' speaker = raz press = nil expect(talk(s, jump) == 5 and seen[2] == s.PsyMuseumPages[1], 'an older line does not eat the first page')\n"
             "expect(talk(stands.PsyMuseumDoor, jump) == 2 and strfind(seen[2], 'disc image') and count('load ACTIONLAND') == 0, 'the door is closed')\n"
             "expect(count('load MUSEUM') == 0, 'the museum is not a level')\n"
             /* Secrets */
             "expect(not PsyMuseumHidden, 'the search is spread out') ticks(15)\n"
             "local n = 0 for i, s in PsyMuseumSecrets do local e = stands['PsyMuseum' .. s.name]\n"
             "  if e then n = n + 1 expect(e.y == 441, 'on top of a beam: ' .. s.name)\n"
             "    expect(e.x >= 5000 and e.x <= 8200 and (abs(e.z + 8710) <= 8 or abs(e.z + 6800) <= 8 or abs(e.x - 6604) <= 8), 'in the middle of it: ' .. e.x .. ' ' .. e.z)\n"
             "    expect(not strfind(e.vars, 'collSphere'), 'Raz can get past')\n"
             "    for j = i + 1, getn(PsyMuseumSecrets) do local o = stands['PsyMuseum' .. PsyMuseumSecrets[j].name]\n"
             "      if o then expect((o.x - e.x) * (o.x - e.x) + (o.z - e.z) * (o.z - e.z) > 250 * 250, 'apart') end end end end\n"
             "expect(PsyMuseumBeamAt(5100, -8700) == 440 and not PsyMuseumBeamAt(5100, -7400), 'Raz needs room to stand')\n"
             "expect(PsyMuseumBeamAt(5700, -7900) == 680, 'the high board is a beam')\n"
             "for i, b in PsyMuseumLevelBeams(PsyMuseumBeams) do if i ~= 'n' then expect(b.y == 440, 'only one height is used') end end\n"
             "expect(n == getn(PsyMuseumSecrets) and labels == 6, 'every secret is hidden, with no label')\n"
             "expect(talk(s, jump) == 5 and strfind(seen[5], 'beams'), 'a hint says to look up')\n"
             "expect(talk(stands.PsyMuseumClimb, jump) == 2 and talk(stands.PsyMuseumCube, jump) == 2, 'secrets talk')\n"
             "expect(count('load TEST_CUBEGRAVITY') == 0, 'a hidden door is closed too')\n"
             "local all = made ticks(5) expect(made == all, 'hidden once')\n"
             /* The way out */
             "level = 'STMU' local loads = count('load CALI') ticks(10) expect(count('load CALI') == loads and PsyLauncherLeft, 'the start menu stays')\n");
    expect_visit("leaving the museum", 0, 1, "", 1);
    visit();
    scenario("museum without beams", "cut_level_museum", MUSEUM_BEFORE,
             "boxes = {boxes[1], boxes[2]} arrive('CALI') ticks(15) expect(made == 6 and getn(PsyMuseumStands[1].pages) == 4, 'no secrets and no hint')\n");
    visit();
    scenario("museum with one short beam", "cut_level_museum", MUSEUM_BEFORE,
             "boxes = {boxes[1], boxes[2], {6000, 6500, 400, 440, -8030, -7970}} arrive('CALI') ticks(15)\n"
             "expect(made == 8 and getn(PsyMuseumStands[1].pages) == 5, 'as many secrets as there is room for')\n");
    visit();
    scenario_with("prototype gallery", "cut_level_museum", MUSEUM_BEFORE, TALK,
             "function openfile(name) if name == 'WorkResource/PCLevelPackFiles/brain-tumbler-MUSGALLERY.txt' or name == 'WorkResource/PCLevelPackFiles/MUSGALLERY.ppf' or name == 'WorkResource/PCLevelPackFiles/MUSGALLERY.apf' then return 1 end end\n"
             "function closefile() end function SetPhysicsFlag() end function SetScale() end\n"
             "function CheckForCollision(x1, y1, z1, x2, y2, z2)\n"
             "  if x1 == x2 and z1 == z2 and y1 > 0 and y2 < 0 then return 1, x1, 0, z1, 0, 1, 0 end return 0 end\n"
             "local complete = openfile function openfile(name) if name == 'WorkResource/PCLevelPackFiles/brain-tumbler-MUSGALLERY.txt' then return 1 end end\n"
             "expect(not PsyMuseumHasGallery(), 'an incomplete gallery stays hidden') openfile = complete\n"
             "arrive('CALI') ticks(2) expect(stands.PsyMuseumGalleryDoor, 'the gallery has a door in the lodge')\n"
             "stands.PsyMuseumGalleryDoor:onItem('') PsyLauncherTick() expect(count('load MUSGALLERY') == 1, 'the door opens the gallery')\n"
             "px, py, pz = 0, 0, 0 arrive('MUSG') ticks(4)\n"
             "expect(PsyLauncherSavesBlocked and stands.PsyMuseumVaultReel and stands.PsyMuseumCircusFlaps, 'the gallery has both exhibits')\n"
             "local a, b = stands.PsyMuseumVaultReel, stands.PsyMuseumCircusFlaps\n"
             "expect(a.x ~= b.x or a.z ~= b.z, 'the exhibits have separate places')\n"
             "expect(talk(a, jump) == 2 and talk(b, jump) == 2, 'both exhibits explain their source')\n"
             "local all = made ticks(4) expect(made == all, 'the gallery is built once')\n"
             "stands.PsyMuseumReturn:onItem('') expect(count('load CALI') > 0, 'the gallery leads back to the lodge')\n");
    visit();
    scenario_with("return from a museum exhibit to the title", "cut_level_museum_doors", MUSEUM_BEFORE, TALK,
             "PsyLauncherSavesBlocked = 1 PsyLauncherVisitMark(1) level = 'CALI' PsyMuseumGo({PsyMuseumLevel = 'ACTIONLAND'})\n"
             "expect(Global.saved.Global.PsyMuseumExhibit, 'the exhibit remembers the museum')\n"
             "level = 'ACTI' PsyMuseumInExhibit = nil PsyMuseumTick() Global.saved = {} level = 'STMU' PsyLauncherSavesBlocked = 1 PsyMuseumTick()\n"
             "expect(count('load CALI') > 0 and PsyMuseumBlockSaves, 'title returns to the museum')\n"
             "level = 'CALI' PsyMuseumTick() PsyMuseumReturn() expect(not (Global.saved and Global.saved.Global and Global.saved.Global.PsyMuseumExhibit), 'the lodge clears the exhibit mark')\n");
    visit();
    /* Loading a level or quitting to title can discard both Lua and saved state. */
    g_psy_saves_blocked = 1;
    scenario_with("entering an exhibit before Lua resets", "cut_level_museum_doors", MUSEUM_BEFORE, TALK,
             "arrive('CALI') PsyMuseumGo({PsyMuseumLevel = 'ACTIONLAND'})\n"
             "expect(not (count('load ACTIONLAND') > 0), 'load waits for the native hook')\n");
    if (!g_psy_museum_exhibit) g_failures++;
    scenario_next("quitting an exhibit with fresh Lua", MUSEUM_BEFORE, "level = 'STMU'\n",
             "expect(count('load CALI') > 0, 'title returns to the lodge without saved state')\n");
    scenario_next("arriving back in the lodge with fresh Lua", MUSEUM_BEFORE, "level = 'CALI'\n",
             "expect(not PsyMuseumInExhibit and PsyMuseumExhibitFinished, 'the exhibit is cleared')\n");
    if (g_psy_museum_exhibit) g_failures++;
    visit();
    scenario_with("museum with the PS2 levels", "cut_level_museum_doors,unlimited_lives", MUSEUM_BEFORE, TALK,
             "expect(raz.stats.dartLives == 5, 'the options still work')\n"
             "arrive('CALI') ticks(15) stands.PsyMuseumDoor:onItem('') PsyLauncherTick() expect(count('load ACTIONLAND') == 1, 'the door opens')\n"
             "ticks(5) expect(talks[stands.PsyMuseumDoor] == 'Talk' and strfind(stands.PsyMuseumDoor.PsyMuseumPages[1], 'open'), 'says so when it does not')\n"
             "for i, s in PsyMuseumSecrets do if s.level then stands['PsyMuseum' .. s.name]:onItem('') PsyLauncherTick()\n"
             "  expect(count('load ' .. s.level) == 1, 'a hidden door opens') end end PsyMuseumGoing = nil\n"
             "local loads = count('load CALI') labels = 0 arrive('ACTI') PsyLauncherTick()\n"
             "expect(count('load CALI') == loads and labels == 1 and stands.PsyMuseumReturn.x == -1424, 'stays in ActionLand')\n"
             "stands.PsyMuseumReturn:onItem('')\n"
             "expect(count('load CALI') == loads + 1 and count('teleport fromCAMA2 levelLoad') == 1, 'comes back to the side door')\n"
             /* The other levels: beside where Raz lands, and not over a hole or behind a wall */
             "boxes = {{-1000, 1000, -20, 0, -1000, 100}, {-1000, 1000, 0, 500, -200, -100}, {60, 90, 0, 500, -1000, 1000}}\n"
             "px, py, pz = 0, 300, 0 PsyMuseumArrived = nil PsyMuseumLastY = nil stands.PsyMuseumReturn = nil arrive('NILA')\n"
             "py = 0 PsyLauncherTick() expect(not stands.PsyMuseumReturn, 'waits until Raz has landed') PsyLauncherTick()\n"
             "local r = stands.PsyMuseumReturn expect(r and r.x == -300 and r.y == 1 and r.z == 0 and r.facing == 90, 'the way back is beside Raz')\n"
             "ticks(12) expect(count('to menu') == 0 and count('load CALI') == loads + 1, 'stays there')\n"
             "expect(getn(messages) == 1 and strfind(messages[1], 'back to the museum'), 'says once how to go back')\n"
             "hold() expect(count('load CALI') == loads + 2 and count('teleport fromCAMA2 levelLoad') == 2, 'holding the key goes back')\n"
             "ticks(3) expect(count('load CALI') == loads + 2, 'once')\n"
             "arrive('CALI') hold() expect(count('load CALI') == loads + 2 and count('to menu') == 0, 'not in the museum itself')\n"
             "PsyMuseumBuilt = 1 level = 'NILA' px = 0 hold() expect(count('load CALI') == loads + 3, 'also right after arriving')\n"
             /* A story save that is loaded in the lodge isn't the museum */
             "Global.saved = {} level = 'CALI' ticks(6) expect(count('to menu') > 0 and not PsyLauncherLeft, 'a loaded save leads to the start menu')\n");
    g_psy_saves_blocked = 0;
    scenario("museum with saving on", "cut_level_museum", MUSEUM_BEFORE, "expect(getn(log) == 0, 'stays out')\n");

    g_psy_saves_switch = switch_saves;
    scenario("standard brain", "standard_brain,unlimited_lives", DOOR_BEFORE, "expect(doors == 0, 'no extra door')\n");
    setenv("BRAIN_TUMBLER_MULTIPLAYER", "asleep", 1);
    scenario("shared brain", "shared_brain", DOOR_BEFORE,
             "local m = Global.levelScript expect(m.Doors[6] and getn(m.PsyEntries) == 4, 'join and three objects')\n"
             "for i=1,4 do m.currentDoor=i m:onItemSelected() expect(picked==i, 'original door') end\n"
             "expect(spheres == 1, 'the join door has the small collision')\n"
             "flags = {} function SetPhysicsFlag(e, f, on) flags[e] = on end\n"
             "function SetEntityCollideGeometry(e) e.shaped = 1 end function HasCollideGeometry(e) return e.shaped end\n"
             "PsyBrainStep(m) expect(not stands.PsyJoinStep, 'no step until its model is written')\n"
             "BrainTumblerDoorBox = 1 PsyBrainStep(m) local step = stands.PsyJoinStep\n"
             "expect(step and flags[step] == 1 and flags[m.Doors[6]] == 0, 'the step takes over from the sphere')\n"
             "stands.PsyJoinStep = nil PsyBrainStep(m) expect(not stands.PsyJoinStep, 'one step a menu')\n"
             "m.PsyStepDone = nil step.shaped = nil local shape = SetEntityCollideGeometry function SetEntityCollideGeometry() end\n"
             "PsyBrainStep(m) expect(not m.PsyStepDone, 'not done until the shape is read') SetEntityCollideGeometry = shape\n"
             "PsyBrainStep(m) expect(m.PsyStepDone == 1 and step.shaped == 1 and not stands.PsyJoinStep, 'tried again on the same object')\n"
             "Global.player.setPosition=function(self,x,y,z) px,py,pz=x,y,z end\n"
             "px,py,pz=-533,-48,-147 PsyBrainSolid() expect(abs(px+533) > 30, 'pushed off the bacon')\n"
             "local ax,ay,az=px,py,pz PsyBrainSolid() expect(px==ax and py==ay and pz==az, 'and then left there')\n"
             "px,py,pz=-533,-48,-100 PsyBrainSolid() expect(pz > -91 and px==-533, 'off its end')\n"
             "px,py,pz=0,0,0 PsyBrainSolid() expect(px==0 and py==0 and pz==0, 'left alone elsewhere')\n"
             "Global.StringTable.Global.GLZZ004TO='options'\n"
             "function PlaySound() end function DrawMainMenuText() end function HideMainMenuText() end\n"
             "local words=Global.StringTable.Global\n"
             "expect(words.GLZZ001TO=='Press /AButton/ to Start Single Player', 'the original doors say single player')\n"
             "language=2 PsyBrainText(m) expect(strfind(words.GLZZ002TO, 'continuer') and strfind(m.PsyEntries[1].prompt, 'rejoindre'), 'French')\n"
             "language=3 PsyBrainText(m) expect(strfind(words.GLZZ003TO, 'laden') and strfind(m.PsyEntries[4].prompt, 'Museum'), 'German')\n"
             "language=9 PsyBrainText(m) expect(strfind(words.GLZZ001TO, 'Single Player'), 'English for the rest')\n"
             "function GetDistance(x,y,z,a,b,c) if x==a and y==b and z==c then return 0 end return 999 end\n"
             "m.bStartPressed=1 m.bDiableTriggers=0\n"
             "px,py,pz=m.PsyEntries[1].x,m.PsyEntries[1].y,m.PsyEntries[1].z PsyBrainTick(m)\n"
             "local jam = m.DoorJamLight[3] expect(jam.x == -49.1 and jam.alpha == 0.2, 'the glow lights the join door')\n"
             "expect(m.DoorRimLight[3].alpha == 1, 'and its rim')\n"
             "px,py,pz=0,0,0 PsyBrainTick(m) PsyBrainTick(m) expect(jam.x == 0 and jam.alpha == 0, 'and back once Raz has left')\n"
             "px,py,pz=m.PsyEntries[1].x,m.PsyEntries[1].y,m.PsyEntries[1].z PsyBrainTick(m)\n"
             "px,py,pz=m.PsyEntries[2].x,m.PsyEntries[2].y,m.PsyEntries[2].z PsyBrainTick(m) expect(jam.x == 0 and jam.alpha == 0, 'and straight to another object')\n"
             "for i,spot in m.PsyEntries do px,py,pz=spot.x,spot.y,spot.z PsyBrainTick(m) m:onItemSelected()\n"
                          " if i==4 then expect(PsyMuseumEntering==1 and not BrainTumblerMultiplayer, 'museum stays offline')\n"
             " else expect(BrainTumblerMultiplayer==spot.key, 'requested panel') BrainTumblerMultiplayer=nil end\n"
             " px=0 PsyBrainTick(m) expect(Global.StringTable.Global.GLZZ004TO=='options', 'options label restored') end\n"
             "PsyBrainTick(m) m.currentDoor=2\n"
             "px,py,pz=m.PsyEntries[1].x,m.PsyEntries[1].y,m.PsyEntries[1].z PsyBrainTick(m)\n"
             "px,py,pz=m.PsyEntries[2].x,m.PsyEntries[2].y,m.PsyEntries[2].z PsyBrainTick(m)\n"
             "px=0 PsyBrainTick(m) expect(m.currentDoor==2, 'join to profile restores real door')\n"
             "px,py,pz=m.PsyEntries[1].x,m.PsyEntries[1].y,m.PsyEntries[1].z PsyBrainTick(m)\n"
             "px=0 PsyBrainTick(m) PsyBrainTick(m) expect(m.currentDoor==2, 'leaving join restores real door')\n");
    scenario("launcher opens Join once", "standard_brain,shared_brain,start_join", DOOR_BEFORE,
             "local m=Global.levelScript expect(PsyStartJoin and not PsyStartJoinUsed, 'waits for the menu')\n"
             "function PlaySound() end function DrawMainMenuText() end function HideMainMenuText() end\n"
             "Global.player.setPosition=function(self,x,y,z) px,py,pz=x,y,z end\n"
             "function GetDistance(x,y,z,a,b,c) if x==a and y==b and z==c then return 0 end return 999 end\n"
             "m.bStartPressed=1 m.bDiableTriggers=0 PsyBrainTick(m)\n"
             "expect(not PsyStartJoin and PsyStartJoinUsed and px==-456 and py==125 and pz==27, 'stands at Join')\n"
             "expect(BrainTumblerMultiplayer=='join' and m.PsyNear.key=='join', 'opens the Join door')\n"
             "BrainTumblerMultiplayer=nil PsyBrainTick(m) expect(not BrainTumblerMultiplayer, 'does not reopen')\n");
    if (g_psy_start_join) { g_failures++; printf("FAILED: Join request was not consumed\n"); }
    unsetenv("BRAIN_TUMBLER_MULTIPLAYER");
    g_psy_saves_switch = NULL;
    scenario("shared brain without save protection", "shared_brain", DOOR_BEFORE,
             "expect(PsySharedBrain and Global.levelScript.PsyEntries and getn(Global.levelScript.PsyEntries) == 3, 'shared menu without museum')\n");
    g_psy_saves_switch = switch_saves;
    scenario("shared brain after single player", "shared_brain", DOOR_BEFORE,
             "expect(PsySharedBrain and Global.levelScript.PsyEntries and Global.levelScript.Doors[6], 'shared brain restored')\n");
    scenario("museum door", "unlimited_lives", DOOR_BEFORE, DOOR_CHECK);
    g_psy_saves_blocked = 0;
    scenario("museum door, but the lodge won't load", "unlimited_lives", DOOR_BEFORE, DOOR_FAILS);
    g_psy_saves_blocked = g_switches = 0;
    scenario("museum door in multiplayer", "unlimited_lives", DOOR_BEFORE_MULTIPLAYER, "expect(doors == 0, 'no door')\n");
    expect_switches("multiplayer", 0, 0);
    scenario("saving goes off and on", "unlimited_lives", DOOR_ENTER, "expect(PsyLauncherSavesBlocked and count('load CALI') == 1, 'off, then in')\n");
    expect_switches("going in", 1, 1);
    scenario("saving back on", "unlimited_lives", DOOR_BEFORE, "expect(not PsyLauncherSavesBlocked and doors == 1, 'on, then the door')\n");
    expect_switches("coming back", 2, 0);
    /* A new level clears Lua, and its script can be late */
    g_psy_saves_blocked = 1;
    scenario("saving stays off while a level starts", "unlimited_lives", DOOR_GAME "Global.levelScript = nil\n",
             "expect(PsyLauncherSavesBlocked and getn(log) == 0, 'nothing happens yet')\n");
    expect_switches("a level without its script", 2, 1);
    scenario("an error in the museum", "unlimited_lives", DOOR_GAME "works = GetCurrentLevelName GetCurrentLevelName = nil\n",
             "expect(PsyLauncherSavesBlocked and doors == 0, 'saving stays off') GetCurrentLevelName = works\n");
    expect_switches("leaving it after an error", 3, 0);
    g_psy_saves_blocked = 1;
    g_museum_fails = 2;
    scenario("a script that loads late", "unlimited_lives", DOOR_GAME "level = 'CALI' Global.saved.Global = {PsyLauncherVisit = 1}\n",
             "expect(PsyLauncherSavesBlocked and labels == 6, 'the museum is there') level = 'STMU'\n");
    expect_switches("leaving it after a late script", 4, 0);
    /* The same for a visit that Brain Tumbler started */
    visit();
    g_psy_level_reached = 1;
    scenario("an error in a visit", "cut_level_museum", DOOR_GAME "works = GetCurrentLevelName GetCurrentLevelName = nil\n",
             "expect(PsyLauncherSavesBlocked and not PsyLauncherLeft, 'the visit goes on') GetCurrentLevelName = works\n");
    expect_visit("an error and the start menu", 0, 1, "", 0);
    /* After a visit that Brain Tumbler started, the start menu gets the door too */
    visit();
    g_psy_level_reached = 1;
    scenario("museum door after a leftover level", "cut_level_loar,unlimited_lives", DOOR_BEFORE,
             "expect(doors == 1 and not PsyLauncherSavesBlocked, 'the door is there')\n");
    expect_visit("the door", 0, 1, ",unlimited_lives,", 0);
    visit();
    g_psy_level_reached = 1;
    scenario("museum door after the museum, with no options on", "cut_level_museum", DOOR_BEFORE, "expect(doors == 0, 'no door')\n");
    /* Multiplayer started during a visit: saving is back on in its own start menu, and the visit is over */
    visit();
    g_psy_level_reached = 1;
    psytweaks_configure("cut_level_loar,unlimited_lives");
    multiplayer_starts("BrainTumblerReloading = 1");
    expect_visit("starting multiplayer in a leftover level", 1, 0, ",cut_level_loar,unlimited_lives,", 0);
    multiplayer_starts("");
    expect_visit("multiplayer's start menu", 0, 1, ",unlimited_lives,", 0);
    g_psy_level_changed = NULL;
    g_psy_level_reached = 0;
    g_psy_saves_blocked = 1;
    g_switches = 0;
    multiplayer_starts("BrainTumblerReloading = 1");
    expect_switches("starting multiplayer in the museum", 0, 1);
    multiplayer_starts("");
    expect_switches("multiplayer's start menu after the museum", 1, 0);
    multiplayer_starts("");
    expect_switches("a frame later", 1, 0);
    g_psy_saves_switch = NULL;

    if (g_failures) {
        printf("%d failed\n", g_failures);
        return EXIT_FAILURE;
    }
    printf("All tweak checks passed\n");
    return EXIT_SUCCESS;
}
