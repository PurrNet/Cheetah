#include <string.h>

#include "purr/predict_rows.h"
#include "purr_test.h"

// Which bytes of a row are set, or aren't: the same as asking each, however many it looks at together
PURR_TEST(predict_rows_bytes_select)
{
    uint8_t bytes[96];
    uint32_t random = 7u;
    for (uint32_t round = 0; round < 40000u; round++) {
        random = random * 1664525u + 1013904223u;
        const uint32_t n = (random >> 8) % 73u, from = (random >> 16) % 9u, rare = (random >> 20) % 5u;
        for (uint32_t i = 0; i < sizeof bytes; i++) {
            random = random * 1664525u + 1013904223u;
            // None, all, few, few that aren't, or as it comes, of any value
            const bool few = (random >> 9) % 40u == 0u;
            const bool set = rare == 0u ? false : rare == 1u ? true : rare == 2u ? few : rare == 3u ? !few : (random >> 12 & 1u) != 0u;
            bytes[i] = set ? (uint8_t)((random >> 24) % 3u == 0u ? 0x80u : (random >> 24) | 1u) : 0u;
        }
        const uint8_t *const at = bytes + from;
        for (uint32_t which = 0; which < 2u; which++) {
            uint16_t expected[80], out[80];
            uint32_t count = 0;
            for (uint32_t i = 0; i < n; i++) if ((at[i] != 0u) == (which != 0u)) expected[count++] = (uint16_t)i;
            PURR_CHECK(purr_bytes_select(at, n, which, NULL, 0u) == count);
            PURR_CHECK(purr_bytes_select(at, n, which, NULL, 1u) == (count ? 1u : 0u));
            const uint32_t cap = round % 80u;
            memset(out, 0xff, sizeof out);
            PURR_CHECK(purr_bytes_select(at, n, which, out, cap) == count);
            const uint32_t given = count < cap ? count : cap;
            PURR_CHECK(memcmp(out, expected, given * sizeof *out) == 0);
            for (uint32_t i = given; i < 80u; i++) PURR_CHECK(out[i] == UINT16_MAX);
        }
        PURR_CHECK(purr_bytes_all_nonzero(at, n) == (memchr(at, 0, n) == NULL));
    }
}

// A world with tasks of three kinds, in chunks of eight: the first two change their owner alone, the last is anybody's
enum { TASK_KINDS = 3, TASK_OWNERS = 9, TASK_NEAR = 4, TASK_MOST = 400 };
typedef struct task_row { purr_task task; uint32_t said, more; } task_row;
typedef struct task_world { purr_table kinds[TASK_KINDS]; purr_entities entities; uint32_t order; } task_world;
typedef struct task_case {
    purr_entity owners[TASK_OWNERS + 1];
    bool texts; // What the frames of the second kind that said 1 lead to differs, though their bytes may be the same
} task_case;
static const uint32_t task_sizes[] = {sizeof(task_row)};
static const purr_columns task_columns = {1, 3, task_sizes};
static const purr_task_kind task_kinds[TASK_KINDS] = {
    {offsetof(task_world, kinds[0]), &task_columns}, {offsetof(task_world, kinds[1]), &task_columns}, {offsetof(task_world, kinds[2]), &task_columns},
};
static const purr_task_tables task_tables = {task_kinds, TASK_KINDS, 0u, offsetof(task_world, entities), NULL};

static uint32_t task_random(uint32_t *const random, const uint32_t most)
{
    *random = *random * 1664525u + 1013904223u;
    return (*random >> 8) % most;
}

static void task_start(task_world *const w, const uint32_t kind, const purr_entity owner, const uint32_t said)
{
    const uint32_t row = purr_table_add(&w->kinds[kind], &task_columns);
    *(task_row *)purr_table_cell(&w->kinds[kind], &task_columns, row, 0u) =
        (task_row){.task = {.order = w->order++, .wake = 7, .owner = owner}, .said = said};
}

// The `which`th of the kind's that are this owner's ends. Whether there is one
static bool task_end(task_world *const w, const uint32_t kind, const purr_entity owner, uint32_t which)
{
    uint32_t order = UINT32_MAX, row = UINT32_MAX, past = 0u;
    for (bool any = true; any; which--, past = order + 1u) { // By when they started: their rows aren't the same in two worlds
        any = false;
        order = UINT32_MAX;
        for (uint32_t i = 0u; i < w->kinds[kind].count; i++) {
            const task_row *const t = purr_table_get(&w->kinds[kind], &task_columns, i, 0u);
            if (!purr_entity_equal(t->task.owner, owner) || t->task.order < past || t->task.order >= order) continue;
            order = t->task.order;
            row = i;
            any = true;
        }
        if (!which) break;
    }
    if (order == UINT32_MAX) return false;
    purr_table_remove_row(&w->kinds[kind], &task_columns, row);
    return true;
}

static bool task_far(void *const context, const purr_entity owner)
{
    const task_case *const of = context;
    for (uint32_t i = TASK_NEAR; i < TASK_OWNERS; i++) if (purr_entity_equal(owner, of->owners[i])) return true;
    return false;
}

static bool task_same(void *const context, const uint32_t kind, const purr_task *const a, const purr_task *const b, const bool same)
{
    const uint32_t said = ((const task_row *)(const void *)a)->said;
    return same && said == ((const task_row *)(const void *)b)->said && !(((const task_case *)context)->texts && kind == 1u && said == 1u);
}

// Every task that isn't left out, by when it started
typedef struct task_seen { uint32_t order, kind; const task_row *row; } task_seen;
static uint32_t tasks_all(task_case *const of, const task_world *const w, task_seen *const out)
{
    uint32_t n = 0u;
    for (uint32_t k = 0u; k < TASK_KINDS; k++) {
        for (uint32_t i = 0u; i < w->kinds[k].count; i++) {
            const task_row *const row = purr_table_get(&w->kinds[k], &task_columns, i, 0u);
            // (The last owner is one only the confirmed world has)
            if (k < 2u && (task_far(of, row->task.owner) || purr_entity_equal(row->task.owner, of->owners[TASK_OWNERS]))) continue;
            uint32_t at = n++;
            for (; at && out[at - 1u].order > row->task.order; at--) out[at] = out[at - 1u];
            out[at] = (task_seen){row->task.order, k, row};
        }
    }
    return n;
}

// What waits in two worlds is the same where all that isn't far is, and goes on in the same order: as a look at each says
PURR_TEST(predict_rows_same_tasks)
{
    uint32_t random = 11u, kept = 0u, refused = 0u, needless = 0u, reordered = 0u;
    for (uint32_t round = 0u; round < 20000u; round++) {
        static task_world p, q;
        static task_seen a[TASK_MOST], b[TASK_MOST];
        memset(&p, 0, sizeof p);
        memset(&q, 0, sizeof q);
        task_case of = {.texts = task_random(&random, 8u) == 0u};
        for (uint32_t i = 0u; i < TASK_OWNERS; i++) of.owners[i] = purr_entity_create(&p.entities);
        const uint32_t before = task_random(&random, 2u) ? task_random(&random, 90u) : task_random(&random, 6u);
        for (uint32_t i = 0u; i < before; i++)
            task_start(&p, task_random(&random, TASK_KINDS), of.owners[task_random(&random, TASK_OWNERS)], task_random(&random, 2u));
        for (uint32_t k = 0u; k < TASK_KINDS; k++) purr_table_copy(&q.kinds[k], &p.kinds[k], &task_columns);
        purr_entities_copy(&q.entities, &p.entities);
        q.order = p.order;
        of.owners[TASK_OWNERS] = purr_entity_create(&q.entities);
        // Both do the same but for what's far. In one of four the predicted world does something else once
        const uint32_t did = task_random(&random, 6u), wrong = task_random(&random, 4u) ? UINT32_MAX : task_random(&random, did + 1u);
        for (uint32_t i = 0u; i <= did; i++) {
            for (uint32_t far = task_random(&random, 4u); far--;) { // (Far ones of a kind that is anybody's count)
                const uint32_t kind = task_random(&random, 2u), who = TASK_NEAR + task_random(&random, TASK_OWNERS + 1u - TASK_NEAR);
                if (task_random(&random, 2u)) task_start(&q, kind, of.owners[who], task_random(&random, 2u));
                else (void)task_end(&q, kind, of.owners[who], task_random(&random, 3u));
            }
            uint32_t kind[2], who[2], said[2], ends[2], which[2];
            for (uint32_t k = 0u; k < 2u; k++) {
                kind[k] = task_random(&random, TASK_KINDS);
                who[k] = task_random(&random, kind[k] == 2u ? TASK_OWNERS : TASK_NEAR);
                said[k] = task_random(&random, 2u);
                ends[k] = task_random(&random, 3u) == 0u;
                which[k] = task_random(&random, 2u);
            }
            const uint32_t how = i == wrong ? 1u + task_random(&random, 4u) : 0u;
            if (how == 4u) { // (One ends, and one like it starts)
                kind[1] = kind[0];
                who[1] = who[0];
                ends[0] = 1u;
                ends[1] = 0u;
                which[0] = task_random(&random, 3u);
            }
            for (uint32_t k = 0u; k < 2u; k++) {
                if (ends[k]) (void)task_end(&q, kind[k], of.owners[who[k]], which[k]);
                else task_start(&q, kind[k], of.owners[who[k]], said[k]);
                const uint32_t mine = how == 1u ? 1u - k : k; // ...the two the other way round, one of them not, saying another thing, or none
                if (how == 4u || (how == 2u && k)) continue;
                if (ends[mine]) (void)task_end(&p, kind[mine], of.owners[who[mine]], which[mine]);
                else task_start(&p, kind[mine], of.owners[who[mine]], how == 3u && k ? 2u : said[mine]);
            }
        }
        const uint32_t n = tasks_all(&of, &p, a), m = tasks_all(&of, &q, b);
        bool same = n == m, old = false, moved = false;
        for (uint32_t i = 0u; same && i < n; i++) {
            purr_task task = a[i].row->task;
            task.order = b[i].order;
            same = a[i].kind == b[i].kind && a[i].row->said == b[i].row->said && !(of.texts && a[i].kind == 1u && a[i].row->said == 1u)
                && !memcmp(&task, &b[i].row->task, sizeof task);
            moved |= a[i].order != b[i].order;
            // One that ended and one like it that started: no order is known between it and what both worlds share
            old |= a[i].order != b[i].order && (a[i].order < before || b[i].order < before);
        }
        static const uint8_t kinds[TASK_KINDS] = {PURR_NEAR_TASK_OWN | PURR_NEAR_TASK_BYTES, PURR_NEAR_TASK_OWN, PURR_NEAR_TASK_BYTES};
        purr_near_tasks with = {&p, &q, &task_tables, kinds, false, task_far, task_same, &of};
        const bool said = purr_near_same_tasks(&with);
        PURR_CHECK(said == same || (same && old));
        kept += said;
        refused += !said;
        needless += same && !said;
        reordered += said && moved;
        with.counted = true; // ...and to have started at the same count
        PURR_CHECK(purr_near_same_tasks(&with) == (said && !moved));
        for (uint32_t k = 0u; k < TASK_KINDS; k++) {
            purr_table_free(&p.kinds[k], &task_columns);
            purr_table_free(&q.kinds[k], &task_columns);
        }
        purr_entities_free(&p.entities);
        purr_entities_free(&q.entities);
    }
    PURR_CHECK(kept > 5000u && refused > 1000u && reordered > 3000u && needless < 500u);
}
