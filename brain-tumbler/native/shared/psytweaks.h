/*
 * Runs tweaks.lua in the game's own script engine. Shared by the Linux, macOS and Windows
 * hooks, which find the Lua functions and call psytweaks_run once per frame.
 */
#ifndef PSYTWEAKS_H
#define PSYTWEAKS_H

#include <stdlib.h>
#include <string.h>
#include "../../../src/core/ambient_volume.h"
#ifdef _WIN32
#include <windows.h>
#endif

#include "museum_lua.h"
#include "tweaks_lua.h"

typedef struct PsyLua {
    int  (*gettop)(void *L);
    void (*settop)(void *L, int index);
    void (*getglobal)(void *L, const char *name);
    int  (*type)(void *L, int index);
    int  (*dostring)(void *L, const char *code);
} PsyLua;

/* Lua 4.0's lua_type result for nil. */
#define PSY_LUA_TNIL 1

/* ",name,name," or empty when every tweak is off. */
static char g_psy_tweaks[512] = "";
static int g_psy_ambient_only = 0;
/* A launcher request is consumed once, even if the start menu is loaded again. */
static int g_psy_start_join = 0;

/* Set by a library once the game can't write saves. A leftover level doesn't start without it. */
static int g_psy_saves_blocked = 0;
/* The game's Lua globals disappear on level loads. -1 means no camera setting was saved. */
static int g_psy_camera_shake_original = -1;

/* Set by the library. It writes what happened to the log, and lets the game write saves again when
 * saving is 1. */
static void (*g_psy_level_changed)(const char *what, int saving) = NULL;

/* 1 once the player has been in the level that they started. */
static int g_psy_level_reached = 0;

/* Survives the game's Lua and saved-state resets when leaving a Museum exhibit. */
static int g_psy_museum_exhibit = 0;

/* Set by a library that can turn saving off and back on while the game runs. Without it, the start
 * menu doesn't get a museum door. */
static void (*g_psy_saves_switch)(int blocked) = NULL;

/* Copies a "name,name" list. Only lowercase letters, digits, '_' and ',' are kept, so the
 * value can't close the Lua string that it is placed in. */
static void psytweaks_configure(const char *list) {
    size_t n = 0;
    int ambient = psy_read_ambient_volume();
    char ambient_token[32];
    char combined[512];
    g_psy_ambient_only = ambient >= 0 && (!list || !*list);
    if (ambient >= 0) {
        snprintf(ambient_token, sizeof(ambient_token), "ambient_volume_%d", ambient);
        if (list && *list && strlen(list) + strlen(ambient_token) + 2 < sizeof(combined)) {
            snprintf(combined, sizeof(combined), "%s,%s", list, ambient_token);
        } else if (!list || !*list) {
            snprintf(combined, sizeof(combined), "%s", ambient_token);
        } else {
            /* Preserve the existing tweaks if the list has no room for another option. */
            combined[0] = '\0';
        }
        if (combined[0]) list = combined;
    }
    g_psy_camera_shake_original = -1;
    g_psy_museum_exhibit = 0;
    g_psy_tweaks[0] = '\0';
    g_psy_start_join = 0;
    if (!list || !*list) return;
    g_psy_tweaks[n++] = ',';
    for (; *list && n + 2 < sizeof(g_psy_tweaks); list++) {
        char c = *list;
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == ',') {
            g_psy_tweaks[n++] = c;
        }
    }
    if (n == 1) {
        g_psy_tweaks[0] = '\0';
        return;
    }
    g_psy_tweaks[n++] = ',';
    g_psy_tweaks[n] = '\0';
    g_psy_start_join = strstr(g_psy_tweaks, ",start_join,") != NULL;
    /* Join explicitly opens the shared brain for this launch, even if Standard Brain is saved. */
    if (g_psy_start_join && strstr(g_psy_tweaks, ",shared_brain,")) {
        char *standard = strstr(g_psy_tweaks, ",standard_brain,");
        if (standard) memmove(standard, standard + strlen(",standard_brain"), strlen(standard + strlen(",standard_brain")) + 1);
    }
}

/* True while multiplayer is on. It has its own copy of the script, with the host's rules. Multiplayer can start and stop
 * while the game runs, and keeps this variable up to date (src/core/multiplayer_switch.h). */
static int psytweaks_in_multiplayer(void) {
#ifdef _WIN32
    char value[8];
    return GetEnvironmentVariableA("BRAIN_TUMBLER_MULTIPLAYER", value, sizeof(value)) == 1 && value[0] == '1';
#else
    const char *value = getenv("BRAIN_TUMBLER_MULTIPLAYER");
    return value && strcmp(value, "1") == 0;
#endif
}

/* True while multiplayer's library waits, so single player is on. */
static int psytweaks_multiplayer_asleep(void) {
#ifdef _WIN32
    char value[8];
    return GetEnvironmentVariableA("BRAIN_TUMBLER_MULTIPLAYER", value, sizeof(value)) == 6 && strcmp(value, "asleep") == 0;
#else
    const char *value = getenv("BRAIN_TUMBLER_MULTIPLAYER");
    return value && strcmp(value, "asleep") == 0;
#endif
}

/* 1 once the player has held the way out of a leftover level: Backspace, or both sticks pressed in. */
static int g_psy_leave = 0;

/* Call this for every frame of a visit, with whether the way out is held and the time in seconds. Returns 1
 * once it was held for a second, and psytweaks_run should follow right away. It has to be let go before it
 * counts again. A long frame, such as a level that loads, starts the second over. */
static int psytweaks_held(int down, double now) {
    static double since, last;
    static int state = 0; /* 0 up, 1 held, 2 used */
    int long_frame = now < last || now - last > 0.5;
    last = now;
    if (!down) {
        state = 0;
    } else if (state == 0 || (state == 1 && long_frame)) {
        state = 1;
        since = now;
    } else if (state == 1 && now - since >= 1.0) {
        state = 2;
        g_psy_leave = 1;
        return 1;
    }
    return 0;
}

static int psytweaks_enabled(void) {
    return g_psy_tweaks[0] != '\0';
}

/* True when the list has a leftover level to start. */
static int psytweaks_cut_level(void) {
    return strstr(g_psy_tweaks, ",cut_level_") != NULL;
}

/* Takes the leftover level out of the list, so that the start menu works as usual. */
static void psytweaks_leave_level(void) {
    int reached = g_psy_level_reached;
    char *from;
    while ((from = strstr(g_psy_tweaks, ",cut_level_")) != NULL) {
        char *to = strchr(from + 1, ',');
        if (!to) to = from + strlen(from);
        memmove(from, to, strlen(to) + 1);
    }
    if (strcmp(g_psy_tweaks, ",") == 0) g_psy_tweaks[0] = '\0';
    if (strncmp(g_psy_tweaks, ",ambient_volume_", strlen(",ambient_volume_")) == 0) {
        const char *end = strchr(g_psy_tweaks + 1, ',');
        g_psy_ambient_only = end && end[1] == '\0';
    }
    g_psy_level_reached = 0;
    g_psy_saves_blocked = 0;
    if (g_psy_level_changed) {
        g_psy_level_changed(reached ? "back in the start menu, so saving is on again"
                                    : "the level didn't load, so saving is on again in the start menu", 1);
    }
}

static int psytweaks_has(const PsyLua *lua, void *L, const char *name) {
    int top = lua->gettop(L), found;
    lua->getglobal(L, name);
    found = lua->type(L, -1) != PSY_LUA_TNIL;
    lua->settop(L, top);
    return found;
}

/* The shared menu can run even when save protection is unavailable. */
static int psytweaks_shared_brain(void) {
    return strstr(g_psy_tweaks, ",shared_brain,") && !strstr(g_psy_tweaks, ",standard_brain,");
}

/* True when the start menu should have a door to the museum: in any game that the script runs in,
 * except during a visit to a leftover level or the museum. */
static int psytweaks_museum_door(void) {
    return g_psy_saves_switch && psytweaks_enabled() && !g_psy_ambient_only && !psytweaks_cut_level() && !strstr(g_psy_tweaks, ",standard_brain,");
}

/* Turns saving off while the museum script asks for it, and tells the script once it's done. */
static int psytweaks_switch_saves(const PsyLua *lua, void *L) {
    int blocked;
    if (!psytweaks_museum_door()) return 0;
    lua->getglobal(L, "PsyMuseumBlockSaves");
    blocked = lua->type(L, -1) != PSY_LUA_TNIL;
    if (blocked == g_psy_saves_blocked) return 0;
    g_psy_saves_switch(blocked);
    g_psy_saves_blocked = blocked;
    return lua->dostring(L, blocked ? "PsyLauncherSavesBlocked = 1" : "PsyLauncherSavesBlocked = nil");
}

/* Multiplayer took over during a visit to a leftover level or the museum. Saving is back on in multiplayer's start menu,
 * and the visit doesn't start again in the next single player menu. Until that menu is there, saving stays off. */
static void psytweaks_end_visit(const PsyLua *lua, void *L) {
    if (!psytweaks_cut_level() && !g_psy_saves_blocked) return;
    if (!psytweaks_has(lua, L, "Global") || psytweaks_has(lua, L, "BrainTumblerReloading")) return;
    if (psytweaks_cut_level()) {
        psytweaks_leave_level();
    } else {
        g_psy_saves_blocked = 0;
        if (g_psy_saves_switch) g_psy_saves_switch(0);
    }
}

/* Loads the museum's script, and lets it add the door when the start menu should have one. */
static int psytweaks_load_museum(const PsyLua *lua, void *L) {
    int rc = 0;
    if (psytweaks_museum_door()) {
        /* A new level clears Lua. Saving that's off stays off until the script knows where the player is. */
        rc = lua->dostring(L, g_psy_saves_blocked ? "PsyMuseumHasDoor = 1 PsyMuseumBlockSaves = 1" : "PsyMuseumHasDoor = 1");
    }
    if (rc == 0 && psytweaks_shared_brain()) {
        rc = lua->dostring(L, g_psy_start_join ? "PsySharedBrain = 1 PsyStartJoin = 1" : "PsySharedBrain = 1");
    }
    return rc == 0 ? lua->dostring(L, PSY_MUSEUM_LUA) : rc;
}

/* Returns 1 after running the tick, 0 when there was nothing to do yet, and -1 when the
 * script did not load. */
static int psytweaks_run(const PsyLua *lua, void *L) {
    int top, loaded, ready, rc = 0;
    if (!lua->gettop || !lua->settop || !lua->getglobal || !lua->type || !lua->dostring || !L) return 0;
    if (psytweaks_in_multiplayer()) {
        if (g_psy_camera_shake_original >= 0) {
            lua->dostring(L, g_psy_camera_shake_original ?
                "if SetCameraShakeEnable then SetCameraShakeEnable(1) end" :
                "if SetCameraShakeEnable then SetCameraShakeEnable(0) end");
            g_psy_camera_shake_original = -1;
        }
        psytweaks_end_visit(lua, L);
        return 0;
    }

    top = lua->gettop(L);
    ready = psytweaks_has(lua, L, "Global");
    loaded = psytweaks_has(lua, L, "PsyLauncherTick");
    if (!ready) return 0;

    if (psytweaks_has(lua, L, "PsyMuseumExhibitFinished")) g_psy_museum_exhibit = 0;
    if (psytweaks_has(lua, L, "PsyMuseumInExhibit")) g_psy_museum_exhibit = 1;

    if (!loaded) {
        char set[sizeof(g_psy_tweaks) + 192];
        strcpy(set, "PsyLauncherTweaks = \"");
        strcat(set, g_psy_tweaks);
        strcat(set, "\"");
        if (g_psy_saves_blocked) strcat(set, " PsyLauncherSavesBlocked = 1");
        if (g_psy_level_reached) strcat(set, " PsyLauncherReached = 1");
        if (g_psy_museum_exhibit) strcat(set, " PsyMuseumInExhibit = 1");
        if (g_psy_camera_shake_original >= 0) {
            strcat(set, g_psy_camera_shake_original ?
                " PsyLauncherOldCameraShake = 1 PsyLauncherOldCameraShakeOn = 1" :
                " PsyLauncherOldCameraShake = 0");
        }
        rc = lua->dostring(L, set);
        if (rc == 0) rc = lua->dostring(L, PSY_TWEAKS_LUA);
        if (rc == 0 && (strstr(g_psy_tweaks, ",cut_level_museum") || psytweaks_museum_door() || psytweaks_shared_brain())) rc = psytweaks_load_museum(lua, L);
    }
    if (rc == 0) {
        rc = lua->dostring(L, g_psy_leave ? "PsyLauncherKey = 1 PsyLauncherTick() PsyLauncherKey = nil" : "PsyLauncherTick()");
        g_psy_leave = 0;
        if (psytweaks_has(lua, L, "PsyMuseumExhibitFinished")) g_psy_museum_exhibit = 0;
        if (g_psy_start_join && psytweaks_has(lua, L, "PsyStartJoinUsed")) g_psy_start_join = 0;
        lua->settop(L, top);
        if (rc == 0) {
            if (g_psy_camera_shake_original < 0 && psytweaks_has(lua, L, "PsyLauncherOldCameraShake")) {
                g_psy_camera_shake_original = psytweaks_has(lua, L, "PsyLauncherOldCameraShakeOn") ? 1 : 0;
            }
            rc = psytweaks_switch_saves(lua, L);
        } else {
            /* The library stops running the script after an error. During a visit, that would leave saving off for the
             * player's own story too, so then it goes on until saving is back. */
            psytweaks_switch_saves(lua, L);
            if (g_psy_saves_blocked) rc = 0;
        }
    } else if (g_psy_saves_blocked) {
        /* The script didn't load, so it's loaded again next time, for the same reason. */
        lua->dostring(L, "PsyLauncherTick = nil");
        rc = 0;
    }
    lua->settop(L, top);
    if (rc == 0 && psytweaks_cut_level()) {
        if (!g_psy_level_reached && psytweaks_has(lua, L, "PsyLauncherReached")) {
            g_psy_level_reached = 1;
            if (g_psy_level_changed) g_psy_level_changed("the level started", 0);
        }
        if (psytweaks_has(lua, L, "PsyLauncherLeft")) {
            psytweaks_leave_level();
            /* The script stays loaded in the start menu, so the door is added here. */
            if (psytweaks_museum_door()) rc = psytweaks_load_museum(lua, L);
            lua->settop(L, top);
        }
    }
    return rc == 0 ? 1 : -1;
}

#endif
