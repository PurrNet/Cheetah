// Which written places keep objects that are in two places at once: see objects.h.
#include "objects.h"

#include "say.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int mark_order(const void *a, const void *b)
{
    const object_mark *x = a, *y = b;
    if (x->line != y->line) return x->line < y->line ? -1 : 1;
    if (x->col != y->col) return x->col < y->col ? -1 : 1;
    return strcmp(x->path, y->path);
}

void object_marks_sort(object_marks *marks)
{
    if (marks->places.count) qsort(marks->places.items, (size_t)marks->places.count, sizeof *marks->places.items, mark_order);
}

bool object_marked(const object_marks *marks, const loc at, int *kind)
{
    if (!marks->places.count || !at.line) return false;
    const object_mark one = {diag_source(at.file)->path, at.line, at.col, 0};
    const object_mark *found = bsearch(&one, marks->places.items, (size_t)marks->places.count, sizeof one, mark_order);
    if (found) *kind = found->kind;
    return found != NULL;
}

object_marks *object_marks_read(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        say_error("can't read '%s', the list of places that keep objects", path);
        return NULL;
    }
    object_marks *marks = NEW(object_marks);
    char line[2048];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (strncmp(line, "type\t", 5) == 0) {
            vec_push(marks->types, str_to_cstr(str_from(line + 5)));
            continue;
        }
        char *tab = strchr(line, '\t');
        object_mark one = {0};
        if (!tab || sscanf(tab, "%d%d%d", &one.line, &one.col, &one.kind) != 3) continue;
        *tab = '\0';
        one.path = str_to_cstr(str_from(line));
        vec_push(marks->places, one);
    }
    fclose(f);
    object_marks_sort(marks);
    return marks;
}
