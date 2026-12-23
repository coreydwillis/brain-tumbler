// The parts of SDL 1.2 that menu_game.c and the mod use. It's a separate library so the mod can hook it.
#include <stdint.h>
#include <unistd.h>

static uint8_t keys[323];

void SDL_GL_SwapBuffers(void) { usleep(16000); }
uint8_t* SDL_GetKeyState(int* count) {
    if (count) *count = sizeof(keys);
    return keys;
}
int SDL_PollEvent(void* event) { return 0; }
uint8_t* menu_game_keys(void) { return keys; }
