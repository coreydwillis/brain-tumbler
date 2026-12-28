/* Checks that saves are kept from changing on Linux, and that they can change again once the player is back in
 * the start menu. Started by scripts/test_tweaks.sh in an empty folder. psysaves.h replaces this program's own
 * file functions, as the library does for the game. */
#define _GNU_SOURCE
#include "../../native/shared/psysaves.h"

#include <sys/stat.h>

static int g_failures = 0;
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); g_failures++; } } while (0)

static int put(const char *path, const char *text) {
    FILE *file = fopen(path, "w");
    return file && fputs(text, file) >= 0 && fclose(file) == 0;
}

static int holds(const char *path, const char *text) {
    char found[64] = "";
    FILE *file = fopen(path, "r");
    if (!file) return 0;
    if (!fgets(found, sizeof(found), file)) found[0] = '\0';
    fclose(file);
    return strcmp(found, text) == 0;
}

int main(void) {
    const char *slot = "Profiles/Profile 1/SavedGame1", *empty = "Profiles/Profile 1/SavedGame2";
    int file;

    unsetenv("PSY_TWEAKS");
    mkdir("Profiles", 0755);
    mkdir("Profiles/Profile 1", 0755);
    CHECK(put(slot, "story") && holds(slot, "story"));

    psysaves_state = -1;
    setenv("PSY_TWEAKS", "cut_level_museum,unlimited_lives", 1);
    CHECK(put(slot, "level") && put(empty, "level") && put("other", "new"));
    file = open(slot, O_WRONLY | O_TRUNC);
    CHECK(file >= 0 && write(file, "x", 1) == 1 && close(file) == 0);
    CHECK(remove(slot) != 0 && unlink(slot) != 0 && rename("other", slot) != 0);
    CHECK(holds(slot, "story") && !holds(empty, "level") && holds("other", "new"));

    psysaves_switch(0);
    CHECK(put(slot, "story 2") && holds(slot, "story 2") && put(empty, "new game") && holds(empty, "new game"));
    CHECK(rename("other", slot) == 0 && remove(empty) == 0 && holds(slot, "new"));

    if (g_failures) return EXIT_FAILURE;
    puts("All save checks passed");
    return EXIT_SUCCESS;
}
