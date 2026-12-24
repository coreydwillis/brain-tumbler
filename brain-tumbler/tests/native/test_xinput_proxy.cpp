/* Checks xinput1_3.dll's controller logic against stand-in controllers and a stand-in game image. */
#include "../../native/windows/xinput1_3_proxy.cpp"

static bool g_connected[4];
static XINPUT_GAMEPAD g_pads[4];
static int g_failures = 0;

static DWORD WINAPI fake_get_state(DWORD slot, XINPUT_STATE *state) {
    if (slot > 3 || !g_connected[slot]) return ERROR_DEVICE_NOT_CONNECTED;
    state->Gamepad = g_pads[slot];
    return ERROR_SUCCESS;
}

#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); g_failures++; } } while (0)

static void reset(bool hotplug) {
    memset(g_connected, 0, sizeof(g_connected));
    memset(g_pads, 0, sizeof(g_pads));
    g_active_slot = 0;
    g_pad_seen = 0;
    g_last_scan = 0;
    g_pad_flag = nullptr;
    g_hotplug_enabled = hotplug ? 1 : 0;
}

int main(int argc, char **argv) {
    g_cfg_loaded = true;
    g_real_xinput = GetModuleHandleW(nullptr);
    p_XInputGetState = fake_get_state;
    XINPUT_STATE st;
    XINPUT_CAPABILITIES caps;

    /* No controller: the game must be told so, or it shows controller prompts to keyboard players */
    for (int hotplug = 0; hotplug < 2; hotplug++) {
        reset(hotplug != 0);
        CHECK(Proxy_XInputGetState(0, &st) == ERROR_DEVICE_NOT_CONNECTED);
        CHECK(Proxy_XInputGetState(0, &st) == ERROR_DEVICE_NOT_CONNECTED);
        CHECK(Proxy_XInputGetCapabilities(0, 0, &caps) == ERROR_DEVICE_NOT_CONNECTED);
    }

    /* A controller in any slot is used, and dropping out lets go of its buttons */
    reset(true);
    g_connected[2] = true;
    g_pads[2].wButtons = XINPUT_GAMEPAD_A;
    CHECK(Proxy_XInputGetState(0, &st) == ERROR_SUCCESS && st.Gamepad.wButtons == XINPUT_GAMEPAD_A);
    g_connected[2] = false;
    CHECK(Proxy_XInputGetState(0, &st) == ERROR_SUCCESS && st.Gamepad.wButtons == 0);
    g_connected[2] = true;
    CHECK(Proxy_XInputGetState(0, &st) == ERROR_SUCCESS && st.Gamepad.wButtons == XINPUT_GAMEPAD_A);

    /* The watcher turns the game's flag on and off as a controller comes and goes */
    unsigned char flag = 0;
    int misses = 0;
    reset(true);
    g_pad_flag = &flag;
    watch_once(&misses);
    CHECK(flag == 0);
    g_connected[1] = true;
    watch_once(&misses);
    CHECK(flag == 1);
    CHECK(Proxy_XInputGetState(0, &st) == ERROR_SUCCESS);
    g_connected[1] = false;
    watch_once(&misses);
    CHECK(flag == 1);
    watch_once(&misses);
    CHECK(flag == 0);

    /* The flag is only taken from the instruction that sets it, and only in writable data */
    static DWORD image_words[0x4000 / 4];
    unsigned char *image = (unsigned char *)image_words;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)image;
    CHECK(find_pad_flag(image) == nullptr);
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = 0x80;
    IMAGE_NT_HEADERS32 *nt = (IMAGE_NT_HEADERS32 *)(image + 0x80);
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->FileHeader.Machine = IMAGE_FILE_MACHINE_I386;
    nt->FileHeader.NumberOfSections = 1;
    nt->FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER32);
    nt->OptionalHeader.SizeOfImage = 0x4000;
    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    sec->VirtualAddress = 0x3000;
    sec->Misc.VirtualSize = 0x1000;
    sec->Characteristics = IMAGE_SCN_MEM_WRITE;
    CHECK(find_pad_flag(image) == nullptr);
    const unsigned char code[] = {0xC6, 0x05, 0, 0, 0, 0, 1, 0x33, 0xC0};
    memcpy(image + kSetFlagRva, code, sizeof(code));
    DWORD address = (DWORD)(ULONG_PTR)(image + 0x3123);
    memcpy(image + kSetFlagRva + 2, &address, 4);
    CHECK(find_pad_flag(image) == image + 0x3123);
    sec->Characteristics = 0;
    CHECK(find_pad_flag(image) == nullptr);
    sec->Characteristics = IMAGE_SCN_MEM_WRITE;
    address = (DWORD)(ULONG_PTR)(image + 0x9000);
    memcpy(image + kSetFlagRva + 2, &address, 4);
    CHECK(find_pad_flag(image) == nullptr);

    /* With a path to the real game, check that its flag is found without running it */
    if (argc > 1) {
        HMODULE game = LoadLibraryExA(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
        CHECK(game != nullptr);
        /* The game always runs at 0x400000 and can't be relocated. If Windows put the file somewhere else
         * here, move the address in the instruction along with it. */
        DWORD protect = 0;
        unsigned char *operand = (unsigned char *)game + kSetFlagRva + 2;
        if (game && VirtualProtect(operand, 4, PAGE_EXECUTE_READWRITE, &protect)) {
            memcpy(&address, operand, 4);
            address += (DWORD)(ULONG_PTR)game - 0x400000;
            memcpy(operand, &address, 4);
        }
        volatile unsigned char *found = game ? find_pad_flag((unsigned char *)game) : nullptr;
        printf("game flag at offset 0x%lx\n", found ? (unsigned long)(found - (unsigned char *)game) : 0ul);
        CHECK(found != nullptr);
    }
    printf(g_failures ? "%d checks failed\n" : "xinput proxy OK\n", g_failures);
    return g_failures ? 1 : 0;
}
