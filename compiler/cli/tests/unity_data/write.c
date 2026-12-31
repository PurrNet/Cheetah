// The C# purr unity writes of a game's types (unity_code.h), from the game's schema and its outline, into a folder
// (unity_data_test.cmake).

#include <stdio.h>
#include <stdlib.h>

#include "sys.h"
#include "unity_code.h"

int main(const int argc, char **argv)
{
    if (argc != 4) {
        fprintf(stderr, "usage: %s <schema.json> <outline.json> <folder>\n", argv[0]);
        return 2;
    }
    char *schema = sys_read_file(argv[1], NULL), *outline = sys_read_file(argv[2], NULL);
    if (!schema || !outline) {
        fprintf(stderr, "can't read %s\n", argv[schema ? 2 : 1]);
        return 1;
    }
    const bool ok = sys_mkdirs(argv[3]) && unity_code_write(argv[3], schema, outline, NULL, 0);
    free(schema);
    free(outline);
    return ok ? 0 : 1;
}
