// A stand-in for the 32-bit Linux game, with just enough of its scripts for the multiplayer menu.
// scripts/test_public_server.sh uses it to host and join without the real game.
//
// DOOR    the brain menu's door to walk to: 1 joins, 3 hosts
// KEYS    SDL 1.2 keys to press, as "frame:key,frame:key"
// FRAMES  how many frames to draw before it closes
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { KEY_COUNT = 323 };

void SDL_GL_SwapBuffers(void);
uint8_t* menu_game_keys(void);

// What the mod looks up in the game
void* gGameApp = 0;
void* script_vm __asm__("_ZN9EScriptVM12m_spScriptVME") = (void*)&gGameApp;
uint8_t seen_logos __asm__("_ZZN9EMainPage10RenderMenuEvE10bSeenLogos") = 1;

void* global_state(void* vm) __asm__("_ZN9EScriptVM14GetGlobalStateEv");
void* global_state(void* vm) { return vm; }

bool in_cutscene(void* vm) __asm__("_ZN9EScriptVM10InCutsceneEv");
bool in_cutscene(void* vm) { return false; }

uint8_t* get_prefs(void* app) __asm__("_ZN7GameApp8GetPrefsEv");
uint8_t* get_prefs(void* app) {
    static uint8_t prefs[64];
    return prefs;
}

void init_profile(void* save, bool on) __asm__("_ZN13ELoadSaveGame15initProfileInfoEb");
void init_profile(void* save, bool on) {}

void set_mouse(float value) __asm__("_Z28DFDInput_SetMouseSensitivityf");
void set_mouse(float value) {}

static char level[64] = "STMU"; // the main menu
static char next_level[64];
static const char* asked = "";
static int door, menu_jump, frame, warp_at;

int lua_dostring(void* lua, const char* code) {
    const char* warp = strstr(code, "__psycoop_warp_to_level('");
    const bool call = strlen(code) < 100; // longer ones define the function
    if (warp && call) {
        sscanf(warp + 25, "%60[^']", next_level);
        warp_at = frame + 60;
    }
    if (!strcmp(code, "__psycoop_menu_door = 0")) door = 0;
    if (strstr(code, "__psycoop_brain_menu_jump()") && call) menu_jump = 2;
    return 0;
}
void lua_getglobal(void* lua, const char* name) { asked = name; }
int lua_gettop(void* lua) { return 0; }
void lua_settop(void* lua, int top) {}
float lua_tonumber(void* lua, int index) {
    if (!strcmp(asked, "__psycoop_menu_door")) return door;
    if (!strcmp(asked, "__psycoop_menu_jump")) return menu_jump;
    if (!strcmp(asked, "__psycoop_hp")) return 100;
    return 1;
}
const char* lua_tostring(void* lua, int index) { return level; }
int lua_type(void* lua, int index) {
    static const char* numbers[] = {"__psycoop_helpers_loaded", "__psycoop_menu_door", "__psycoop_menu_jump", "__psycoop_hp"};
    for (int i = 0; i < 4; ++i) {
        if (!strcmp(asked, numbers[i])) return 2;
    }
    return strcmp(asked, "__psycoop_level") ? 0 : 3;
}

static void press_keys(const char* list) {
    memset(menu_game_keys(), 0, KEY_COUNT);
    for (const char* at = list; at && *at; at = strchr(at, ',')) {
        if (*at == ',') ++at;
        int when, key;
        if (sscanf(at, "%d:%d", &when, &key) == 2 && key >= 0 && key < KEY_COUNT && frame >= when && frame < when + 4) {
            menu_game_keys()[key] = 1;
        }
    }
}

int main(void) {
    const char* frames = getenv("FRAMES");
    const char* door_to_use = getenv("DOOR");
    const int last = frames ? atoi(frames) : 1200;
    for (frame = 0; frame < last; ++frame) {
        if (frame == 60) door = door_to_use ? atoi(door_to_use) : 3;
        if (warp_at && frame == warp_at) {
            usleep(1500000); // a level load
            strcpy(level, next_level);
        }
        press_keys(getenv("KEYS"));
        SDL_GL_SwapBuffers();
    }
    return 0;
}
