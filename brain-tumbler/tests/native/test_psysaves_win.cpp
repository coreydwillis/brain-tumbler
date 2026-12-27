/* Checks that saves are kept from changing on Windows. This program stands in for the game: it imports the
   same file functions. Given the path of a real Psychonauts.exe, it also checks that game's imports without starting it. */
#include "../../native/windows/psysaves_win.h"

static int g_failures = 0;
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); g_failures++; } } while (0)

static bool put(const char *path, const char *text) {
    HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD written = 0;
    if (file == INVALID_HANDLE_VALUE) return false;
    BOOL ok = WriteFile(file, text, (DWORD)strlen(text), &written, nullptr);
    return CloseHandle(file) && ok && written == strlen(text);
}

static bool holds(const char *path, const char *text) {
    char found[64] = "";
    DWORD read = 0;
    HANDLE file = CreateFileA(path, GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    ReadFile(file, found, sizeof(found) - 1, &read, nullptr);
    CloseHandle(file);
    return strcmp(found, text) == 0;
}

int main(int argc, char **argv) {
    const char *slot = "Profiles\\Profile 1\\SavedGame1", *empty = "Profiles\\Profile 1\\SavedGame2";
    const char *profile = "PROFILES/Profile 1/Raz.ini", *prefs = "WorkResource\\SavedGames\\savegameprefs.ini";
    const char *other = "DisplaySettings.ini";
    CreateDirectoryA("Profiles", nullptr);
    CreateDirectoryA("Profiles\\Profile 1", nullptr);
    CreateDirectoryA("WorkResource", nullptr);
    CreateDirectoryA("WorkResource\\SavedGames", nullptr);
    DeleteFileA(empty);
    remove("moved.ini");
    CHECK(put(slot, "story") && put(profile, "raz") && put(prefs, "prefs") && put(other, "old"));

    /* A program without the game's imports is refused, and saving stays on */
    CHECK(!psysaves_block(GetModuleHandleW(L"kernel32.dll")));
    CHECK(put(slot, "story 2") && holds(slot, "story 2"));

    CHECK(psysaves_block(GetModuleHandleW(nullptr)));

    /* What the save menu does with a used slot: remove it, fill it with zeros, then write the save */
    CHECK(DeleteFileA(slot));
    CHECK(put(slot, "zeros") && put(slot, "level"));
    CHECK(holds(slot, "story 2"));
    CHECK(put(empty, "level") && GetFileAttributesA(empty) == INVALID_FILE_ATTRIBUTES);

    /* Every other way to open a save for writing */
    const DWORD creates[] = { CREATE_NEW, CREATE_ALWAYS, OPEN_EXISTING, OPEN_ALWAYS, TRUNCATE_EXISTING };
    const DWORD accesses[] = { GENERIC_READ, GENERIC_WRITE, GENERIC_READ | GENERIC_WRITE, FILE_APPEND_DATA, DELETE, GENERIC_ALL };
    for (DWORD create : creates) {
        for (DWORD access : accesses) {
            HANDLE file = CreateFileA(slot, access, 0, nullptr, create, FILE_ATTRIBUTE_NORMAL, nullptr);
            DWORD written;
            if (file != INVALID_HANDLE_VALUE) {
                WriteFile(file, "x", 1, &written, nullptr);
                CloseHandle(file);
            }
            CHECK(holds(slot, "story 2"));
        }
    }
    CHECK(CreateFileA(empty, GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr) == INVALID_HANDLE_VALUE &&
          GetLastError() == ERROR_FILE_NOT_FOUND);
    const char *modes[] = { "w", "a", "r+", "wb" };
    for (const char *mode : modes) {
        FILE *file = fopen(profile, mode);
        CHECK(file != nullptr);
        if (file) {
            fputs("x", file);
            file = freopen(prefs, mode, file);
            CHECK(file != nullptr);
            if (file) {
                fputs("x", file);
                fclose(file);
            }
        }
        CHECK(holds(profile, "raz") && holds(prefs, "prefs"));
    }
    CHECK(remove(slot) != 0 && rename(slot, "moved.ini") != 0 && rename(other, slot) != 0);
    CHECK(holds(slot, "story 2") && holds(other, "old"));

    /* Loading works, and other files can still change */
    char line[16] = "";
    FILE *file = fopen(profile, "r");
    CHECK(file && fgets(line, sizeof(line), file) && strcmp(line, "raz") == 0);
    if (file) fclose(file);
    CHECK(put(other, "new") && holds(other, "new"));
    psysaves_switch(0);
    CHECK(put(slot, "story 3") && holds(slot, "story 3"));
    CHECK(remove(profile) == 0 && put(profile, "raz"));
    psysaves_switch(1);
    CHECK(put(slot, "level") && holds(slot, "story 3"));
    CHECK(rename(other, "moved.ini") == 0 && remove("moved.ini") == 0);

    /* Back in the start menu, the game saves as usual, with the same imports */
    psysaves_switch(0);
    CHECK(DeleteFileA(slot) && GetFileAttributesA(slot) == INVALID_FILE_ATTRIBUTES);
    CHECK(put(slot, "story 3") && holds(slot, "story 3"));
    CHECK(put(empty, "new game") && holds(empty, "new game"));
    file = fopen(profile, "w");
    CHECK(file && fputs("raz 2", file) >= 0 && fclose(file) == 0 && holds(profile, "raz 2"));
    CHECK(rename(empty, "moved.ini") == 0 && remove("moved.ini") == 0 && remove(slot) == 0);

    if (argc > 1) {
        HMODULE game = LoadLibraryExA(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
        CHECK(game && psysaves_find(game));
    }
    if (!g_failures) puts("Save protection checks passed");
    return g_failures != 0;
}
