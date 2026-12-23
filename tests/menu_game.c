// Stand-in game: enough of the scripts for the brain menu. KEYS="frame:key,..." presses SDL 1.2 keys.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
void SDL_GL_SwapBuffers(void); uint8_t* fake_keys(void);
void* gGameApp=0;
void* vm_slot __asm__("_ZN9EScriptVM12m_spScriptVME")=(void*)&gGameApp;
void* gs(void*v) __asm__("_ZN9EScriptVM14GetGlobalStateEv"); void* gs(void*v){return v;}
_Bool ic(void*v) __asm__("_ZN9EScriptVM10InCutsceneEv"); _Bool ic(void*v){return 0;}
uint8_t* gp(void*v) __asm__("_ZN7GameApp8GetPrefsEv"); uint8_t* gp(void*v){static uint8_t b[64];return b;}
uint8_t seen __asm__("_ZZN9EMainPage10RenderMenuEvE10bSeenLogos")=1; void ip(void*a,_Bool b) __asm__("_ZN13ELoadSaveGame15initProfileInfoEb"); void ip(void*a,_Bool b){} void ms(float f) __asm__("_Z28DFDInput_SetMouseSensitivityf"); void ms(float f){}
static char level[64]="STMU"; static int door,jump,frame,warp_at; static char next[64]; static const char*cur;
int lua_dostring(void*L,const char*c){
  const char*w=strstr(c,"__psycoop_warp_to_level('");
  if(w && strlen(c)<100){ sscanf(w+25,"%60[^']",next); warp_at=frame+60; }
  if(!strcmp(c,"__psycoop_menu_door = 0")) door=0;
  if(strstr(c,"__psycoop_brain_menu_jump()")&&strlen(c)<100) jump=2;
  if(strstr(c,"__psycoop_hud_msg('")&&strlen(c)<400) {}
  return 0; }
void lua_getglobal(void*L,const char*n){cur=n;}
int lua_gettop(void*L){return 0;} void lua_settop(void*L,int t){}
static int isnum(const char*n){return !strcmp(n,"__psycoop_helpers_loaded")||!strcmp(n,"__psycoop_menu_door")||!strcmp(n,"__psycoop_menu_jump")||!strcmp(n,"__psycoop_hp");}
float lua_tonumber(void*L,int i){ if(!strcmp(cur,"__psycoop_menu_door"))return door; if(!strcmp(cur,"__psycoop_menu_jump"))return jump; if(!strcmp(cur,"__psycoop_hp"))return 100; return 1;}
const char* lua_tostring(void*L,int i){return level;}
int lua_type(void*L,int i){ if(isnum(cur))return 2; if(!strcmp(cur,"__psycoop_level"))return 3; return 0;}
int main(void){
  int frames=atoi(getenv("FRAMES")?getenv("FRAMES"):"1200"); int dr=atoi(getenv("DOOR")?getenv("DOOR"):"3");
  for(frame=0;frame<frames;frame++){
    if(frame==60)door=dr;
    if(warp_at&&frame==warp_at){ usleep(1500000); strcpy(level,next); }
    memset(fake_keys(),0,323);
    char k[512]; strncpy(k,getenv("KEYS")?getenv("KEYS"):"",511); k[511]=0;
    for(char*t=strtok(k,",");t;t=strtok(0,",")){int f,c; if(sscanf(t,"%d:%d",&f,&c)==2&&frame>=f&&frame<f+4)fake_keys()[c]=1;}
    if(getenv("STOP")&&frame==atoi(getenv("STOP"))){fprintf(stderr,"(game stops drawing)\n");sleep(atoi(getenv("STOPSEC")));fprintf(stderr,"(draws again)\n");}
    SDL_GL_SwapBuffers();
  } return 0; }
