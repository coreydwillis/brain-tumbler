/*
 * Keeps leftover levels and the museum from changing the player's saves on Windows, as ../shared/psysaves.h does
 * on Linux and macOS. While one runs, anything the game writes to a save or profile goes to NUL, and
 * those files can't be removed or renamed. Reading them still works.
 *
 * psysaves_switch ends that when the player goes back to the start menu.
 *
 * Multiplayer uses it too, only for the autosaves: it defines PSYSAVES_IS_SAVE(path) to say which files are kept.
 * As on the other systems, a slot without a story then refuses to be written.
 *
 * The game's own functions run as usual. Only its imports of the file functions are replaced.
 */
#ifndef PSYSAVES_WIN_H
#define PSYSAVES_WIN_H

#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>

typedef HANDLE(WINAPI *psysaves_create_fn)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
typedef BOOL(WINAPI *psysaves_delete_fn)(LPCSTR);
typedef FILE *(__cdecl *psysaves_fopen_fn)(const char *, const char *);
typedef FILE *(__cdecl *psysaves_freopen_fn)(const char *, const char *, FILE *);
typedef int(__cdecl *psysaves_remove_fn)(const char *);
typedef int(__cdecl *psysaves_rename_fn)(const char *, const char *);

static psysaves_create_fn psysaves_next_create;
static psysaves_delete_fn psysaves_next_delete;
static psysaves_fopen_fn psysaves_next_fopen;
static psysaves_freopen_fn psysaves_next_freopen;
static psysaves_remove_fn psysaves_next_remove;
static psysaves_rename_fn psysaves_next_rename;

/* Off until psysaves_switch turns it on. The replaced functions then only pass calls on. */
static volatile LONG psysaves_blocked = 0;

static void psysaves_switch(int blocked) {
    InterlockedExchange(&psysaves_blocked, blocked ? 1 : 0);
}

static bool psysaves_contains(const char *text, const char *lowercase) {
    size_t n = strlen(lowercase);
    for (; *text; text++) {
        if (_strnicmp(text, lowercase, n) == 0) return true;
    }
    return false;
}

static bool psysaves_is_save(const char *path) {
#ifdef PSYSAVES_IS_SAVE
    return psysaves_blocked && PSYSAVES_IS_SAVE(path);
#else
    return path && psysaves_blocked && (psysaves_contains(path, "savedgame") || psysaves_contains(path, "profiles\\") ||
                    psysaves_contains(path, "profiles/"));
#endif
}

static bool psysaves_exists(const char *path) {
    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
}

/* True for a kept save without a story, only in multiplayer. The profile is still written there, and would list a
 * save that isn't in the slot. The game fills unused slots with zeros. */
static bool psysaves_refused(const char *path) {
#ifdef PSYSAVES_IS_SAVE
    if (!psysaves_is_save(path)) return false;
    char start[64];
    DWORD size = 0;
    HANDLE file = psysaves_next_create(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError(); /* after any other error, it may hold a story */
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    BOOL read = ReadFile(file, start, sizeof(start), &size, nullptr);
    CloseHandle(file);
    if (!read) return false;
    for (DWORD i = 0; i < size; i++) {
        if (start[i]) return false;
    }
    return true;
#else
    (void)path;
    return false;
#endif
}

static bool psysaves_mode_writes(const char *mode) {
    return !mode || strpbrk(mode, "wa+") != nullptr;
}

static HANDLE WINAPI psysaves_create(
    LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security, DWORD create, DWORD flags, HANDLE like
) {
    const DWORD reading = GENERIC_READ | FILE_GENERIC_READ;
    bool reads = !(access & ~reading) && create == OPEN_EXISTING && !(flags & FILE_FLAG_DELETE_ON_CLOSE);
    if (reads || !psysaves_is_save(path)) {
        return psysaves_next_create(path, access, share, security, create, flags, like);
    }
    bool exists = psysaves_exists(path);
    if (!exists && (create == OPEN_EXISTING || create == TRUNCATE_EXISTING)) {
        SetLastError(ERROR_FILE_NOT_FOUND);
        return INVALID_HANDLE_VALUE;
    }
    if (exists && create == CREATE_NEW) {
        SetLastError(ERROR_FILE_EXISTS);
        return INVALID_HANDLE_VALUE;
    }
    if (psysaves_refused(path)) {
        SetLastError(ERROR_ACCESS_DENIED);
        return INVALID_HANDLE_VALUE;
    }
    HANDLE file = psysaves_next_create(
        "NUL", access & (GENERIC_READ | GENERIC_WRITE), FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr
    );
    if (file != INVALID_HANDLE_VALUE) {
        SetLastError(exists && (create == CREATE_ALWAYS || create == OPEN_ALWAYS) ? ERROR_ALREADY_EXISTS : ERROR_SUCCESS);
    }
    return file;
}

/* The save menu removes a slot's file before writing it, so it's told that this worked. */
static BOOL WINAPI psysaves_delete(LPCSTR path) {
    if (psysaves_is_save(path) && psysaves_exists(path)) return TRUE;
    return psysaves_next_delete(path);
}

static FILE *__cdecl psysaves_fopen(const char *path, const char *mode) {
    if (psysaves_mode_writes(mode) && psysaves_refused(path)) return nullptr;
    return psysaves_next_fopen(psysaves_mode_writes(mode) && psysaves_is_save(path) ? "NUL" : path, mode);
}

static FILE *__cdecl psysaves_freopen(const char *path, const char *mode, FILE *file) {
    if (psysaves_mode_writes(mode) && psysaves_refused(path)) {
        if (file) fclose(file); /* freopen closes it also when it fails */
        return nullptr;
    }
    return psysaves_next_freopen(psysaves_mode_writes(mode) && psysaves_is_save(path) ? "NUL" : path, mode, file);
}

static int __cdecl psysaves_remove(const char *path) {
    return psysaves_is_save(path) ? -1 : psysaves_next_remove(path);
}

static int __cdecl psysaves_rename(const char *from, const char *to) {
    return psysaves_is_save(from) || psysaves_is_save(to) ? -1 : psysaves_next_rename(from, to);
}

struct PsySavesHook {
    const char *name;
    void *replacement;
    void **next;
    void **slot; /* the game's import, once found */
};

static PsySavesHook psysaves_hooks[] = {
    { "CreateFileA", (void *)psysaves_create, (void **)&psysaves_next_create, nullptr },
    { "DeleteFileA", (void *)psysaves_delete, (void **)&psysaves_next_delete, nullptr },
    { "fopen", (void *)psysaves_fopen, (void **)&psysaves_next_fopen, nullptr },
    { "freopen", (void *)psysaves_freopen, (void **)&psysaves_next_freopen, nullptr },
    { "remove", (void *)psysaves_remove, (void **)&psysaves_next_remove, nullptr },
    { "rename", (void *)psysaves_rename, (void **)&psysaves_next_rename, nullptr },
};

/* Other ways to change a file. The game imports none of them, so one that does isn't the game this was made for. */
static bool psysaves_unhandled(const char *name) {
    static const char *const names[] = {
        "CreateFileW", "CreateFile2", "DeleteFileW", "OpenFile", "_lopen", "_lcreat",
        "fopen_s", "freopen_s", "_wfopen", "_wfopen_s", "_wfreopen", "_fsopen", "_wfsopen",
        "_open", "_wopen", "_sopen", "_sopen_s", "_wsopen", "_wsopen_s", "_creat", "_wcreat",
        "_unlink", "_wunlink", "unlink", "_wremove", "_wrename",
    };
    static const char *const starts[] = { "MoveFile", "CopyFile", "ReplaceFile" };
    for (const char *other : names) {
        if (strcmp(name, other) == 0) return true;
    }
    for (const char *start : starts) {
        if (strncmp(name, start, strlen(start)) == 0) return true;
    }
    return false;
}

/* Finds the game's imports. False when they aren't the ones expected. */
static bool psysaves_find(HMODULE game) {
    uint8_t *base = (uint8_t *)game;
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)base;
    if (!base || dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    const IMAGE_NT_HEADERS *nt = (const IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    DWORD imports = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!imports) return false;

    for (PsySavesHook &hook : psysaves_hooks) hook.slot = nullptr;
    for (const IMAGE_IMPORT_DESCRIPTOR *dll = (const IMAGE_IMPORT_DESCRIPTOR *)(base + imports); dll->Name; dll++) {
        if (!dll->OriginalFirstThunk) return false; /* its imports have no names left to check */
        const IMAGE_THUNK_DATA *name = (const IMAGE_THUNK_DATA *)(base + dll->OriginalFirstThunk);
        IMAGE_THUNK_DATA *address = (IMAGE_THUNK_DATA *)(base + dll->FirstThunk);
        for (; name->u1.AddressOfData; name++, address++) {
            if (IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal)) continue;
            const char *function = (const char *)((const IMAGE_IMPORT_BY_NAME *)(base + name->u1.AddressOfData))->Name;
            if (psysaves_unhandled(function)) return false;
            for (PsySavesHook &hook : psysaves_hooks) {
                if (strcmp(function, hook.name) != 0) continue;
                if (hook.slot) return false;
                hook.slot = (void **)&address->u1.Function;
            }
        }
    }
    for (const PsySavesHook &hook : psysaves_hooks) {
        if (!hook.slot) return false;
    }
    return true;
}

/* Puts the replacements in place, with saving still on. When it returns false, nothing was changed. */
static bool psysaves_install(HMODULE game) {
    const size_t count = sizeof(psysaves_hooks) / sizeof(psysaves_hooks[0]);
    DWORD old[count];
    if (!psysaves_find(game)) return false;
    size_t ready = 0;
    while (ready < count && VirtualProtect(psysaves_hooks[ready].slot, sizeof(void *), PAGE_READWRITE, &old[ready])) ready++;
    if (ready == count) {
        for (PsySavesHook &hook : psysaves_hooks) {
            *hook.next = *hook.slot;
            *hook.slot = hook.replacement;
        }
    }
    /* Last to first, because two imports on one page share its protection. */
    for (size_t i = ready; i > 0; i--) {
        DWORD ignored;
        VirtualProtect(psysaves_hooks[i - 1].slot, sizeof(void *), old[i - 1], &ignored);
    }
    return ready == count;
}

/* Turns saving off until psysaves_switch(0), or changes nothing and returns false. */
static bool psysaves_block(HMODULE game) {
    if (!psysaves_install(game)) return false;
    psysaves_switch(1);
    return true;
}

#endif
