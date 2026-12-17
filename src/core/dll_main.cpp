#ifdef _WIN32
#include <windows.h>

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID /*lpReserved*/) {
    if (ul_reason_for_call == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        // TODO(M0): Spawn psycoopdx bootstrap thread & attach Phase 1 EngineAdapter
    } else if (ul_reason_for_call == DLL_PROCESS_DETACH) {
        // TODO(M0): Cleanly disconnect netcode & remove hooks
    }
    return TRUE;
}
#endif
