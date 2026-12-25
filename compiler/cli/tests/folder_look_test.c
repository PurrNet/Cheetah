// One look at a folder (folders.h): until it ends, what's asked of the folder is answered as the system answered it
// when the look began, by every call and under either of its names.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "folders.h"
#include "purr_test.h"
#include "sys.h"

#define ROOT "folder_look_out"

static void put(const char *path, const char *text)
{
    char *dir = path_dir(path);
    PURR_CHECK(sys_mkdirs(dir));
    free(dir);
    PURR_CHECK(sys_write_text(path, text));
}

typedef struct told {
    char text[8192];
    size_t len;
} told;

static void tell(told *t, const char *what, const char *path, const unsigned long long n)
{
    // By what's under the folder looked at, whichever of its names it was asked by
    const char *local = strstr(path, ROOT "/");
    t->len += (size_t)snprintf(t->text + t->len, sizeof t->text - t->len, "%s %s %llu\n", what, local ? local : path, n);
    if (t->len >= sizeof t->text) abort();
}

static void tell_path(void *user, const char *path) { tell(user, "find", path, 0); }
static void tell_own(void *user, const char *path) { tell(user, "own", path, 0); }
static void tell_sized(void *user, const char *path, const unsigned long long size) { tell(user, "size", path, size); }
static void tell_entry(void *user, const char *name, const bool is_folder) { tell(user, "list", name, is_folder); }

static void tell_info(void *user, const folder_entry_info *e)
{
    tell(user, e->is_folder ? "folder" : "file", e->name, e->is_folder ? 0 : e->size);
    if (!e->is_folder) tell(user, "version", e->name, e->version);
}

static bool enter_a(void *user, const char *folder)
{
    (void)user;
    return strstr(folder, "/A/") != NULL;
}

// Everything the calls say of the folder called `name`
static void ask(told *t, const char *name)
{
    t->len = 0;
    char path[1024];
    const char *const folders[] = {"", "A/", "A/Deep/", "Kept~/", ".hidden/", "Pack/", "Nothing/"};
    folder_find(name, ".purr", tell_path, t);
    folder_find_own(name, ".purr", tell_own, t);
    folder_find_files(name, tell_sized, t);
    folder_find_files_in(name, enter_a, tell_sized, t);
    for (size_t i = 0; i < sizeof folders / sizeof folders[0]; i++) {
        snprintf(path, sizeof path, "%s%s", name, folders[i]);
        folder_list(path, tell_entry, t);
        folder_entries(path, tell_info, t);
        tell(t, "packages", folders[i], folder_has_file(path, "purr.packages"));
        tell(t, "no file", folders[i], folder_has_file(path, "Deep")); // A folder isn't one
    }
}

PURR_TEST(folder_look_answers_as_the_folder_was)
{
    sys_remove_tree(ROOT);
    put(ROOT "/one.purr", "1");
    put(ROOT "/other.txt", "four");
    put(ROOT "/A/two.purr", "22");
    put(ROOT "/A/Deep/three.purr", "333");
    put(ROOT "/A/Deep/.kept", "");
    put(ROOT "/Kept~/four.purr", "4444");
    put(ROOT "/.hidden/five.purr", "55555");
    put(ROOT "/Pack/purr.packages", "package Pack");
    put(ROOT "/Pack/Inner/six.purr", "666666");
    char *whole = path_absolute(ROOT), *name = path_join(whole, "");
    static told before, during, after;
    ask(&before, ROOT "/");
    PURR_CHECK(strstr(before.text, "find " ROOT "/Pack/Inner/six.purr") != NULL);
    PURR_CHECK(strstr(before.text, "own " ROOT "/Pack/Inner/six.purr") == NULL);
    PURR_CHECK(strstr(before.text, "own " ROOT "/A/Deep/three.purr") != NULL);
    PURR_CHECK(strstr(before.text, "size " ROOT "/Kept~/four.purr 4") != NULL);
    PURR_CHECK(strstr(before.text, "five.purr 5") != NULL); // Asked of itself, a hidden folder is told
    PURR_CHECK(strstr(before.text, "find " ROOT "/.hidden") == NULL);

    folder_look_begin(name, ROOT "/");
    ask(&during, ROOT "/");
    PURR_CHECK(strcmp(before.text, during.text) == 0);
    ask(&during, name);
    PURR_CHECK(strcmp(before.text, during.text) == 0);
    // What changes now isn't in it, and a look inside it is the same one
    put(ROOT "/A/seven.purr", "7777777");
    PURR_CHECK(sys_remove(ROOT "/A/two.purr"));
    folder_look_begin(name, NULL);
    ask(&during, ROOT "/");
    PURR_CHECK(strcmp(before.text, during.text) == 0);
    folder_look_end();
    ask(&during, name);
    PURR_CHECK(strcmp(before.text, during.text) == 0);
    folder_look_end();

    ask(&after, ROOT "/");
    PURR_CHECK(strstr(after.text, "find " ROOT "/A/seven.purr") != NULL && strstr(after.text, "A/two.purr") == NULL);
    // A folder that isn't there has nothing in it, and a look at another takes nothing from this one
    folder_look_begin(ROOT "/Nothing/", NULL);
    ask(&during, ROOT "/");
    PURR_CHECK(strcmp(after.text, during.text) == 0);
    folder_look_end();
    free(name);
    free(whole);
    sys_remove_tree(ROOT);
}
