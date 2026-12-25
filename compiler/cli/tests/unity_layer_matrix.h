// A project's Layer Collision Matrix as Unity writes it in DynamicsManager.asset and Physics2DSettings.asset, for the
// tests of what the bake reads of it: a row to a layer, each its four bytes in hex, lowest first.
#pragma once

#include <stdio.h>
#include <string.h>

enum { MATRIX_LAYERS = 32, MATRIX_ROW = 8, MATRIX_DIGITS = MATRIX_LAYERS * MATRIX_ROW };

typedef struct layer_matrix {
    char digits[MATRIX_DIGITS + 1];
} layer_matrix;

static inline void matrix_row(layer_matrix *matrix, const int layer, const char digits[MATRIX_ROW + 1])
{
    memcpy(matrix->digits + layer * MATRIX_ROW, digits, MATRIX_ROW);
}

// Unity's default: every layer meets every other
static inline layer_matrix matrix_default(void)
{
    layer_matrix matrix = {{0}};
    memset(matrix.digits, 'f', MATRIX_DIGITS);
    return matrix;
}

// ...but for Default and layer 8, each without the other's bit as Physics.IgnoreLayerCollision(0, 8) leaves them
static inline layer_matrix matrix_without_0_and_8(void)
{
    layer_matrix matrix = matrix_default();
    matrix_row(&matrix, 0, "fffeffff");
    matrix_row(&matrix, 8, "feffffff");
    return matrix;
}

// ...and Default and layer 31 too: the last row, and its row's last byte
static inline layer_matrix matrix_without_0_and_8_and_31(void)
{
    layer_matrix matrix = matrix_without_0_and_8();
    matrix_row(&matrix, 0, "fffeff7f");
    matrix_row(&matrix, 31, "feffffff");
    return matrix;
}

// What the build says of a matrix it can't read: `written`, what follows the key in ProjectSettings/<file> (a list where it
// starts with a bracket), set on the page `page` of Project Settings
static inline const char *matrix_unread(const char *file, const char *page, const char *written)
{
    static char said[1024];
    char found[128];
    const size_t n = strlen(written);
    if (written[0] == '[') snprintf(found, sizeof found, "a list");
    else snprintf(found, sizeof found, "%zu characters ending in \"%s\"", n, written + (n > 8 ? n - 8 : 0));
    snprintf(said, sizeof said,
             "ProjectSettings/%s: warning: Cheetah can't read which layers collide (the Layer Collision Matrix in Project "
             "Settings > %s), so in the match every layer collides with every other. Update PurrNet Cheetah: a newer Unity can "
             "save the matrix in a way this version doesn't know. If the warning stays, close Unity, open "
             "ProjectSettings/%s in a text editor, delete the line that starts with m_LayerCollisionMatrix, open Unity, set "
             "the matrix again and save the project. (Cheetah found %s there, instead of 256 hex digits.)\n",
             file, page, file, found);
    return said;
}
