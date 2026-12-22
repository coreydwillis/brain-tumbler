/*
 * Runs native/shared/tweaks.lua in Lua 4.0 against stand-ins for the game's objects.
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
    "Global = {player = raz, levelScript = {}}\n"
    "bear = add('global.enemies.Bear', {rAlertTrigger = 1, killSelf = die})\n"
    "newBear = add('global.enemies.Bear', {killSelf = die})\n"
    "cougar = add('Global.Enemies.Cougar', {rAlertTrigger = 1, killSelf = die})\n"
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
    "function fire(name) return {stop = function(self) note(%name .. ' stop') end,\n"
    "  attach = function(self, to, bone, run) note(%name .. ' start') end} end\n"
    "butcher = add('mc.characters.Butcher', {turnCleaverFireOn = die, rLeftCleaverFire = fire('left'), rRtCleaverFire = fire('right')})\n";

static const char ALL_ON[] =
    "expect(raz.stats.dartLives == 5, 'lives are refilled')\n"
    "expect(raz.stats.psiBlastAmmo == 30 and nativeAmmo == 30, 'PSI Blast ammo is refilled')\n"
    "expect(raz.stats.confusionAmmo == 5, 'Confusion ammo is refilled')\n"
    "expect(count('regen') == 1, 'the health timer starts once')\n"
    "expect(count('global.enemies.Bear died') == 1, 'a bear is removed once, after its setup')\n"
    "expect(count('Global.Enemies.Cougar died') == 1, 'the cougar is removed')\n"
    "expect(count('global.enemies.Censor died') == 0, 'other enemies stay')\n"
    "for i, a in {squirrel, bird, gull} do a:onNewMoveMelee() a:onPsiBlast()\n"
    "  expect(a.ImmuneToMelee == 1 and a.ImmuneToPsiBlast == 2 and a.Telekinesis == 0 and a.firestartResistance == 0, a.Type) end\n"
    "expect(count('ca.characters.Squirrel died') == 0, 'squirrels are safe')\n"
    "thief:onNewMoveMelee() expect(count('ca.characters.ScavengerSquirrel died') == 1, 'the acorn squirrel is unchanged')\n"
    "local lines = milkman.tDefaultResponse.Activate.tQuickActivateLines\n"
    "expect(getn(lines) == 2 and lines[1][1].line == 'a' and lines[1][1].ownerOverride == raz and lines[2][1].line == 'b', 'lines are grouped once')\n"
    "lines = milkman.tDefaultResponse.Grouped.tQuickActivateLines\n"
    "expect(lines[1][2].line == 'd' and lines[2][1] == 'e', 'grouped lines are unchanged')\n"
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

static const char MULTIPLAYER_CHECK[] =
    "expect(raz.stats.dartLives == 2 and getn(log) == 0 and not scans, 'multiplayer is left alone')\n";

static int g_failures = 0;

static void must(lua_State *L, const char *code) {
    if (lua_dostring(L, code) != 0) {
        g_failures++;
        printf("FAILED: script error\n");
    }
}

static void scenario(const char *name, const char *tweaks, const char *before, const char *check) {
    static const PsyLua api = {
        (int (*)(void *))lua_gettop, (void (*)(void *, int))lua_settop,
        (void (*)(void *, const char *))lua_getglobal, (int (*)(void *, int))lua_type,
        (int (*)(void *, const char *))lua_dostring,
    };
    lua_State *L = lua_open(0);
    int i, top;
    printf("%s\n", name);
    lua_baselibopen(L);
    lua_strlibopen(L);
    lua_mathlibopen(L);
    psytweaks_configure(tweaks);
    top = lua_gettop(L);
    if (psytweaks_run(&api, L) != 0) {
        g_failures++;
        printf("FAILED: ran before the game was ready\n");
    }
    must(L, WORLD);
    if (before) must(L, before);
    for (i = 0; i < 3; i++) {
        if (psytweaks_run(&api, L) != 1) {
            g_failures++;
            printf("FAILED: tick\n");
        }
    }
    must(L, check);
    if (lua_gettop(L) != top) {
        g_failures++;
        printf("FAILED: Lua stack changed\n");
    }
    lua_getglobal(L, "failures");
    if (lua_type(L, -1) != LUA_TNIL) g_failures += (int)lua_tonumber(L, -1);
    lua_close(L);
}

int main(void) {
    static const char all[] =
        "no_predators,protect_animals,unlimited_lives,unlimited_ammo,regenerate_health,"
        "fix_raz_lines,fix_fred_props,fix_cleaver_fire";

    psytweaks_configure("");
    if (psytweaks_enabled()) g_failures++;
    psytweaks_configure("a\"b;\n");
    if (strcmp(g_psy_tweaks, ",ab,") != 0) g_failures++;

    scenario("all options", all, NULL, ALL_ON);
    scenario("half damage", "half_damage", NULL, HALF);
    scenario("no damage", "no_damage", NULL, NONE);
    scenario("high rank", all, HIGH_RANK, HIGH_RANK_CHECK);
    scenario("multiplayer", all, "__psycoop_helpers_loaded = 1", MULTIPLAYER_CHECK);

    if (g_failures) {
        printf("%d failed\n", g_failures);
        return EXIT_FAILURE;
    }
    printf("All tweak checks passed\n");
    return EXIT_SUCCESS;
}
