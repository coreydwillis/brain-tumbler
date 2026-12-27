/* Checks that multiplayer keeps the saves that the game writes by itself, on Windows and Linux. This program stands in
   for the game, and saves the way the game does. */
#include "../../../src/core/autosave_path.h"

#include <cstdio>
#include <cstring>
#include <string>

static bool g_multiplayer = false;
#define PSYSAVES_IS_SAVE(path) (g_multiplayer && psycoop::is_autosave_path(path))

#ifdef _WIN32
#include "../../native/windows/psysaves_win.h"
static bool erase(const char *path) { return DeleteFileA(path) != 0; }
static bool put(const std::string &path, const std::string &text) {
    HANDLE file = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD written = 0;
    if (file == INVALID_HANDLE_VALUE) return false;
    BOOL ok = WriteFile(file, text.data(), (DWORD)text.size(), &written, nullptr);
    return CloseHandle(file) && ok && written == text.size();
}
static void folder(const char *path) { CreateDirectoryA(path, nullptr); }
#else
#include "../../native/shared/psysaves.h"
#include <sys/stat.h>
static bool erase(const char *path) { return unlink(path) == 0; }
static bool put(const std::string &path, const std::string &text) {
    int file = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (file < 0) return false;
    bool ok = write(file, text.data(), text.size()) == (ssize_t)text.size();
    return close(file) == 0 && ok;
}
static void folder(const char *path) { mkdir(path, 0755); }
#endif

static int g_failures = 0;
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); g_failures++; } } while (0)

static const std::string kUnused(0xf000, '\0');
static std::string slot(int number) { return "Profiles/Profile 1/SavedGame" + std::to_string(number); }
static std::string story(const char *text) { return std::string(8, '\0') + text; } // a save starts with 8 empty bytes

static std::string get(const std::string &path) {
    std::string text;
    if (FILE *file = fopen(path.c_str(), "rb")) {
        char part[4096];
        for (size_t size; (size = fread(part, 1, sizeof(part), file)) > 0;) text.append(part, size);
        fclose(file);
    } else {
        text = "none";
    }
    return text;
}

/* ELoadSaveGame::Save: remove the slot, fill it with zeros, then write it. The profile lists the slot if that worked. */
static bool save(int number, const std::string &text) {
    if (erase(slot(number).c_str())) put(slot(number), kUnused);
    return put(slot(number), text);
}

int main() {
    folder("Profiles");
    folder("Profiles/Profile 1");
#ifdef _WIN32
    CHECK(psysaves_block(GetModuleHandleW(nullptr)));
#endif
    for (int i = 0; i < 7; i++) put(slot(i), kUnused);

    for (int number : { 0, 6 }) {
        /* A slot without a story stays unused, and the game is told */
        g_multiplayer = true;
        CHECK(!save(number, story("room")) && get(slot(number)) == kUnused);
        g_multiplayer = false;
        CHECK(erase(slot(number).c_str()));
        g_multiplayer = true;
        CHECK(!save(number, story("room")) && get(slot(number)) == "none");
        CHECK(!fopen(slot(number).c_str(), "wb") && get(slot(number)) == "none");
#ifdef _WIN32
        CHECK(!freopen(slot(number).c_str(), "wb", fopen("other", "wb")) && get(slot(number)) == "none");
#endif

        /* A story stays, and the game goes on as if it had saved, so that the profile still lists it */
        g_multiplayer = false;
        CHECK(save(number, story("mine")) && get(slot(number)) == story("mine"));
        g_multiplayer = true;
        CHECK(save(number, story("room")) && get(slot(number)) == story("mine"));
        FILE *file = fopen(slot(number).c_str(), "wb");
        CHECK(file && fputs("room", file) >= 0);
        file = file ? freopen("other", "wb", file) : nullptr;
        if (file) fclose(file);
        CHECK(remove(slot(number).c_str()) != 0 && rename("other", slot(number).c_str()) != 0);
        CHECK(get(slot(number)) == story("mine"));

        /* Single player saves again */
        g_multiplayer = false;
        CHECK(save(number, story("later")) && get(slot(number)) == story("later"));
    }

    /* The slots in the journal and the profile are saved in multiplayer too */
    g_multiplayer = true;
    CHECK(save(1, story("picked")) && get(slot(1)) == story("picked"));
    CHECK(put("Profiles/Profile 1/Raz.ini", "volume") && get("Profiles/Profile 1/Raz.ini") == "volume");

    if (!g_failures) puts("Autosave checks passed");
    return g_failures != 0;
}
