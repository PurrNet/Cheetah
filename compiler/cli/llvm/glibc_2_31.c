// The few functions of newer glibcs that the C++ library and LLVM's own release ask for, built as they are on newer
// systems, for a purr that runs from glibc 2.31 on (cmake/linux-toolchain.cmake, cmake/LLVM.cmake). Each does what
// glibc's does. Linked into purr only: a game is C compiled against glibc 2.31's headers, and needs none of them.
//
// One more that something asks for stops purr's link, which names it: it goes here.
#define _GNU_SOURCE
#include <link.h>
#include <malloc.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>

// 2.32. Whether the process never had a second thread, which lets the C++ library count without atomics: never said
extern char __libc_single_threaded;
char __libc_single_threaded = 0;

// 2.33. malloc's numbers, as size_t where the older function's are int
struct purr_mallinfo2 {
    size_t arena, ordblks, smblks, hblks, hblkhd, usmblks, fsmblks, uordblks, fordblks, keepcost;
};
struct purr_mallinfo2 mallinfo2(void);
struct purr_mallinfo2 mallinfo2(void)
{
    const struct mallinfo m = mallinfo();
#define WIDE(field) .field = (size_t)(unsigned)m.field
    return (struct purr_mallinfo2){WIDE(arena), WIDE(ordblks), WIDE(smblks), WIDE(hblks), WIDE(hblkhd),
                                   WIDE(usmblks), WIDE(fsmblks), WIDE(uordblks), WIDE(fordblks), WIDE(keepcost)};
#undef WIDE
}

// 2.35. The loaded program or library an address is in, and its unwind table: how GCC's runtime walks a stack
struct purr_dl_find_object {
    unsigned long long flags;
    void *map_start, *map_end;
    struct link_map *link_map;
    void *eh_frame;
    unsigned long long reserved[7];
};

typedef struct search {
    uintptr_t address;
    struct purr_dl_find_object *out;
} search;

static int look_in(struct dl_phdr_info *info, size_t size, void *user)
{
    (void)size;
    const search *s = user;
    uintptr_t start = UINTPTR_MAX, end = 0, table = 0;
    bool inside = false;
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const ElfW(Phdr) *part = &info->dlpi_phdr[i];
        const uintptr_t at = info->dlpi_addr + part->p_vaddr;
        if (part->p_type == PT_GNU_EH_FRAME) table = at;
        if (part->p_type != PT_LOAD) continue;
        if (at < start) start = at;
        if (at + part->p_memsz > end) end = at + part->p_memsz;
        if (s->address >= at && s->address < at + part->p_memsz) inside = true;
    }
    if (!inside || !table) return 0;
    memset(s->out, 0, sizeof *s->out);
    s->out->map_start = (void *)start;
    s->out->map_end = (void *)end;
    s->out->eh_frame = (void *)table;
    return 1;
}

int _dl_find_object(void *address, struct purr_dl_find_object *out);
int _dl_find_object(void *address, struct purr_dl_find_object *out)
{
    search s = {(uintptr_t)address, out};
    return dl_iterate_phdr(look_in, &s) ? 0 : -1;
}

// 2.36. A random number from the system
uint32_t arc4random(void);
uint32_t arc4random(void)
{
    uint32_t value;
    if (getentropy(&value, sizeof value) != 0) abort(); // As glibc's does: there's no other number to give
    return value;
}

// 2.38. C23's, which read 0b too: purr's own are C's before it, and what asks for these never passes such a number
unsigned long __isoc23_strtoul(const char *text, char **end, int base);
unsigned long __isoc23_strtoul(const char *text, char **end, int base)
{
    return strtoul(text, end, base);
}
