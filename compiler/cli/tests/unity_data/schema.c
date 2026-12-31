// A game's schema, as its library gives it to purr unity, into the file named (unity_data_test.cmake).

#include <stdio.h>
#include <stdlib.h>

#include "purr/embed_game.h"

extern const purr_embed_game purr_game_embed;

int main(const int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: %s <schema.json>\n", argv[0]);
        return 2;
    }
    const uint32_t size = purr_game_embed.schema(NULL, 0);
    char *text = malloc((size_t)size + 1u);
    if (!text) abort();
    purr_game_embed.schema(text, size + 1u);
    FILE *file = fopen(argv[1], "wb");
    const bool ok = file && fwrite(text, 1, size, file) == size;
    if (!file || fclose(file) != 0 || !ok) {
        fprintf(stderr, "can't write %s\n", argv[1]);
        return 1;
    }
    free(text);
    return 0;
}
