// What stands for a Unity editor in batch.mjs's own test (batch_test.mjs), which has no editor: a program started
// as an editor is (-batchmode -nographics -logFile <file> ...), that writes the words after -say to its log and ends
// with the number after -code. It ends with 3 where it was given no log, 4 where the log can't be written and 5
// where it was not started in batch mode with no graphics.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    const char *log = NULL, *words = "", *code = "0";
    int batch = 0, graphics = 1;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-batchmode") == 0) batch = 1;
        else if (strcmp(argv[i], "-nographics") == 0) graphics = 0;
        else if (i + 1 >= argc) break;
        else if (strcmp(argv[i], "-logFile") == 0) log = argv[++i];
        else if (strcmp(argv[i], "-say") == 0) words = argv[++i];
        else if (strcmp(argv[i], "-code") == 0) code = argv[++i];
    }
    if (!log) return 3;
    FILE *file = fopen(log, "wb");
    if (!file) return 4;
    fprintf(file, "%s\n", words);
    fclose(file);
    if (!batch || graphics) return 5;
    return atoi(code);
}
