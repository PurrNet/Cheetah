// purr_unreal_rules: what a tick of rules written in C++ costs once they are Purr, beside the same rules in Purr by hand
// (rules/Source, rules/hand.purr). Both games are given the same things and played as long, and have to come to the same.
//   purr_unreal_rules <purr_unreal> <the C++, built> <the Purr, built>
#if !defined(_WIN32) && !defined(_DEFAULT_SOURCE)
#define _DEFAULT_SOURCE // clock_gettime under strict C
#endif

#include <stdlib.h>

#include "program.h"

enum { KINDS = 4, TICKS = 240, WARMUP = 30 };

static const char *const kinds[KINDS] = {"1,000 chase the nearest of 200", "10,000 fall and bounce", "10,000 turn and go", "10,000 flags in one loop"};

// Where everything is and what the rig counted
static double sum(const purr_unreal_api *api, purr_unreal_match *m)
{
    double all = 0;
    purr_unreal_rows rows;
    if (purr_unreal_column(api, m, "Transform", "localPosition", 12, &rows))
        for (uint32_t k = 0; k < rows.count; k++) {
            float at[3];
            memcpy(at, rows.values + (size_t)k * rows.stride, sizeof at);
            all += (double)at[0] + 3 * (double)at[1] + 7 * (double)at[2];
        }
    int32_t count = 0;
    if (purr_unreal_column(api, m, "ARig", "Count", 4, &rows) && rows.count) memcpy(&count, rows.values, sizeof count);
    return all + count;
}

static bool fill(const purr_unreal_api *api, purr_unreal_match *m, const int32_t which)
{
    char why[512] = "";
    purr_unreal_rows rig;
    purr_unreal_entity e;
    uint32_t row = 0;
    if (!api->rows(m, api->type(m, "ARig"), &rig) || rig.count != 1) return false;
    memcpy(&row, rig.rows, sizeof row);
    const purr_unreal_value v = {.data = &which, .size = sizeof which};
    if (api->entity(m, row, &e) && api->command(m, "ARig_Fill", e.birth, e.lineage, &v, 1, why, sizeof why)) return true;
    printf("     %s\n", why);
    return false;
}

static void play(const purr_unreal_api *api, const char *folder, const char *name, double came_to[KINDS])
{
    char why[1024] = "";
    purr_unreal_match *m = api->open(folder, "", PURR_UNREAL_PLAYER, "", "", why, sizeof why);
    if (!m) {
        printf("     %s\n", why);
        check(false, name);
        return;
    }
    api->request(m, PURR_UNREAL_START, NULL, 0);
    for (int i = 0; i < 5; i++) api->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
    for (int32_t kind = 0; kind < KINDS; kind++) {
        static double tick[TICKS], none[TICKS];
        if (!fill(api, m, kind)) check(false, kinds[kind]);
        for (int i = -WARMUP; i < TICKS; i++) {
            const double from = micros();
            api->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
            const double mid = micros();
            api->frame(m, 0, 1280, 720, NULL); // The frame alone, with no tick due
            if (i >= 0) tick[i] = mid - from, none[i] = micros() - mid;
        }
        qsort(tick, TICKS, sizeof *tick, compare_times);
        qsort(none, TICKS, sizeof *none, compare_times);
        came_to[kind] = sum(api, m);
        printf("[measured] %s, %s: %.0f us (p95 %.0f), %.0f of it a frame with no tick\n", kinds[kind], name, tick[TICKS / 2], tick[TICKS * 95 / 100], none[TICKS / 2]);
    }
    api->close(m);
}

int main(const int argc, char **argv)
{
    const purr_unreal_api *api = argc > 3 ? load_bridge(argv[1]) : NULL;
    if (!api) return 2;
    double lowered[KINDS] = {0}, hand[KINDS] = {0};
    play(api, argv[2], "C++", lowered);
    play(api, argv[3], "by hand", hand);
    for (int k = 0; k < KINDS; k++) {
        if (memcmp(&lowered[k], &hand[k], sizeof lowered[k]) != 0) printf("     %s: %.17g, and %.17g by hand\n", kinds[k], lowered[k], hand[k]);
        check(memcmp(&lowered[k], &hand[k], sizeof lowered[k]) == 0, kinds[k]);
    }
    return failed != 0;
}
