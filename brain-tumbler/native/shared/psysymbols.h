/*
 * Finds a function or variable of the game by its symbol name. dlsym only sees names that the
 * game exports, so this also reads the full symbol table that the Linux and macOS builds ship with.
 */
#ifndef PSYSYMBOLS_H
#define PSYSYMBOLS_H

#include <dlfcn.h>
#include <stdint.h>
#include <string.h>

#ifdef __APPLE__

#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>

/* Libraries that were put into the game can come before it in dyld's list, so it isn't always image 0. */
static uint32_t psy_program_image(void) {
    uint32_t i;
    for (i = 0; i < _dyld_image_count(); i++) {
        const struct mach_header *header = _dyld_get_image_header(i);
        if (header && header->filetype == MH_EXECUTE) return i;
    }
    return 0;
}

static void *psy_symtab_lookup(const char *name) {
    const uint32_t image = psy_program_image();
    const struct mach_header_64 *header = (const struct mach_header_64 *)_dyld_get_image_header(image);
    const struct symtab_command *table = NULL;
    const struct segment_command_64 *linkedit = NULL;
    const struct load_command *cmd;
    const struct nlist_64 *symbols;
    const char *names;
    uintptr_t slide, base;
    uint32_t i;
    if (!header || header->magic != MH_MAGIC_64) return NULL;

    cmd = (const struct load_command *)(header + 1);
    for (i = 0; i < header->ncmds; i++) {
        if (cmd->cmd == LC_SYMTAB) {
            table = (const struct symtab_command *)cmd;
        } else if (cmd->cmd == LC_SEGMENT_64 &&
                   strcmp(((const struct segment_command_64 *)cmd)->segname, SEG_LINKEDIT) == 0) {
            linkedit = (const struct segment_command_64 *)cmd;
        }
        cmd = (const struct load_command *)((const char *)cmd + cmd->cmdsize);
    }
    if (!table || !linkedit) return NULL;

    slide = (uintptr_t)_dyld_get_image_vmaddr_slide(image);
    base = (uintptr_t)linkedit->vmaddr - (uintptr_t)linkedit->fileoff + slide;
    symbols = (const struct nlist_64 *)(base + table->symoff);
    names = (const char *)(base + table->stroff);
    for (i = 0; i < table->nsyms; i++) {
        uint32_t at = symbols[i].n_un.n_strx;
        if ((symbols[i].n_type & N_STAB) || (symbols[i].n_type & N_TYPE) != N_SECT) continue;
        /* Names have an extra underscore in front here. */
        if (at == 0 || at + 1 >= table->strsize || names[at] != '_') continue;
        if (strcmp(names + at + 1, name) == 0) return (void *)((uintptr_t)symbols[i].n_value + slide);
    }
    return NULL;
}

#else

#include <elf.h>
#include <fcntl.h>
#include <link.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

/* The first object is the program itself. Its base is 0 unless it can be loaded anywhere. */
static int psy_program_base(struct dl_phdr_info *info, size_t size, void *out) {
    (void)size;
    *(uintptr_t *)out = (uintptr_t)info->dlpi_addr;
    return 1;
}

static void *psy_symtab_lookup(const char *name) {
    void *found = NULL;
    struct stat st;
    const char *file;
    const ElfW(Ehdr) *header;
    const ElfW(Shdr) *sections;
    size_t size, i, k;
    int fd = open("/proc/self/exe", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return NULL;
    if (fstat(fd, &st) != 0 || (size_t)st.st_size < sizeof(ElfW(Ehdr))) {
        close(fd);
        return NULL;
    }
    size = (size_t)st.st_size;
    file = (const char *)mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (file == (const char *)MAP_FAILED) return NULL;

    header = (const ElfW(Ehdr) *)file;
    if (memcmp(header->e_ident, ELFMAG, SELFMAG) != 0 || header->e_shentsize != sizeof(ElfW(Shdr)) ||
        header->e_shoff > size || header->e_shnum > (size - header->e_shoff) / sizeof(ElfW(Shdr))) {
        munmap((void *)file, size);
        return NULL;
    }
    sections = (const ElfW(Shdr) *)(file + header->e_shoff);
    for (i = 0; i < header->e_shnum && !found; i++) {
        const ElfW(Shdr) *table = &sections[i], *strings;
        const ElfW(Sym) *symbols;
        const char *names;
        if (table->sh_type != SHT_SYMTAB || table->sh_link >= header->e_shnum) continue;
        strings = &sections[table->sh_link];
        if (table->sh_offset > size || table->sh_size > size - table->sh_offset ||
            strings->sh_offset > size || strings->sh_size > size - strings->sh_offset ||
            strings->sh_size == 0 || file[strings->sh_offset + strings->sh_size - 1] != '\0') {
            continue;
        }
        symbols = (const ElfW(Sym) *)(file + table->sh_offset);
        names = file + strings->sh_offset;
        for (k = 0; k < table->sh_size / sizeof(ElfW(Sym)); k++) {
            if (symbols[k].st_shndx == SHN_UNDEF || symbols[k].st_value == 0 ||
                symbols[k].st_name >= strings->sh_size || strcmp(names + symbols[k].st_name, name) != 0) {
                continue;
            }
            uintptr_t base = 0;
            if (header->e_type == ET_DYN) dl_iterate_phdr(psy_program_base, &base);
            found = (void *)(base + (uintptr_t)symbols[k].st_value);
            break;
        }
    }
    munmap((void *)file, size);
    return found;
}

#endif

static void *psy_find_symbol(const char *name) {
    void *found = dlsym(RTLD_DEFAULT, name);
    return found ? found : psy_symtab_lookup(name);
}

#endif
