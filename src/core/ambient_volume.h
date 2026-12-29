#pragma once

/* The launchers and both game hooks share this local, per-player preference.
 * A missing or invalid file leaves the game's effects volume behavior intact. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#ifdef _WIN32
#include <wchar.h>
#endif

static inline int psy_parse_ambient_volume(const char *data, size_t length) {
    char line[32];
    if (!data || !length || length >= sizeof(line) || memchr(data, '\0', length)) return -1;
    memcpy(line, data, length);
    line[length] = '\0';
    char *end;
    long value = strtol(line, &end, 10);
    if (end == line) return -1;
    while (isspace((unsigned char)*end)) ++end;
    return *end == '\0' && value >= 0 && value <= 100 ? (int)value : -1;
}

static inline int psy_read_ambient_volume(void) {
    char line[32];
    FILE *file;
#if defined(_WIN32)
    wchar_t path[4096];
    const wchar_t *base = _wgetenv(L"APPDATA");
    const wchar_t *suffix = L"/BrainTumblerMultiplayer/ambient-volume.txt";
    if (!base || !*base || wcslen(base) + wcslen(suffix) + 1 > sizeof(path) / sizeof(*path)) return -1;
    wcscpy(path, base);
    wcscat(path, suffix);
    file = _wfopen(path, L"rb");
#else
    char path[4096];
    const char *base = NULL, *suffix = NULL;
#if defined(__APPLE__)
    base = getenv("HOME");
    suffix = "/Library/Application Support/BrainTumblerMultiplayer/ambient-volume.txt";
#else
    base = getenv("XDG_CONFIG_HOME");
    suffix = "/brain-tumbler-multiplayer/ambient-volume.txt";
    if (!base || !*base) {
        base = getenv("HOME");
        suffix = "/.config/brain-tumbler-multiplayer/ambient-volume.txt";
    }
#endif
    if (!base || !*base || strlen(base) + strlen(suffix) + 1 > sizeof(path)) return -1;
    strcpy(path, base);
    strcat(path, suffix);
    file = fopen(path, "rb");
#endif
    if (!file) return -1;
    size_t length = fread(line, 1, sizeof(line) - 1, file);
    int ok = fgetc(file) == EOF && !ferror(file);
    fclose(file);
    if (!ok) return -1;
    return psy_parse_ambient_volume(line, length);
}
