#include <stdint.h>
#include <unistd.h>
void SDL_GL_SwapBuffers(void){ usleep(16000); }
static uint8_t keys[323];
uint8_t* fake_keys(void){ return keys; }
uint8_t* SDL_GetKeyState(int* n){ if(n)*n=323; return keys; }
int SDL_PollEvent(void*e){return 0;}
