#include "lead.h"

#include <stdio.h>
#include <stdlib.h>

// Three misses among the last 16 attempts warrant more room. Wait for 48
// consecutive timely attempts before probing one tick lower. A new setting
// is judged solely on its own traffic, even when old replies arrive in a burst.
static void observe(cr_lead *lead, uint32_t generation, bool late)
{
    if (generation != lead->generation) return;
    lead->recent = ((lead->recent << 1) | (uint32_t)late) & 0xffffu;
    lead->clean = late ? 0u : lead->clean + 1u;
    uint32_t next = lead->value;
    const uint32_t two = lead->recent & (lead->recent - 1u);
    if (late && (two & (two - 1u)) && next < CR_MAX_LEAD) {
        next += (lead->recent & 7u) == 7u ? 2u : 1u;
        if (next > CR_MAX_LEAD) next = CR_MAX_LEAD;
    } else if (lead->clean >= 48 && next > CR_MIN_LEAD) {
        next--;
    }
    if (next != lead->value) *lead = (cr_lead){.value = next, .generation = generation + 1u};
}

void cr_timing_init(cr_timing *t, const cr_arrival *arrivals, uint32_t count,
                    uint32_t slot, bool impair, bool adaptive)
{
    t->adaptive = adaptive;
    t->highest = CR_SEND_LEAD;
    bool seen[CR_TICKS] = {false};
    for (uint32_t i = 0; i < count; i++) {
        const cr_arrival *a = &arrivals[i];
        if (a->player != slot || a->kind != CR_INPUT || seen[a->tick]) continue;
        seen[a->tick] = true;
        // Same opportunity set in both runs. The first arrival for a tick
        // decides whether it belongs to a scripted fault, including repeats.
        cr_attempt *attempt = &t->attempts[a->tick];
        if (impair && (cr_held_input(a) || cr_dropped_input(a->tick))) continue;
        attempt->eligible = true;
    }
}

void cr_timing_attach(cr_timing *t, uint32_t tick)
{
    t->lead = (cr_lead){.value = CR_SEND_LEAD, .generation = t->lead.generation + 1u};
    for (uint32_t i = tick; i < CR_TICKS; i++) t->attempts[i].generation = 0;
}

void cr_timing_sample(cr_timing *t, uint32_t first, uint32_t end, double now)
{
    for (uint32_t i = first; i < end; i++) t->attempts[i].sampled = now;
}

void cr_timing_send(cr_timing *t, uint32_t tick)
{
    if (!t->attempts[tick].generation) t->attempts[tick].generation = t->lead.generation;
}

bool cr_timing_close(cr_timing *t, uint32_t tick, bool late, double now)
{
    const cr_attempt *a = &t->attempts[tick];
    t->live++;
    t->total += t->lead.value;
    if (!a->eligible) return true;
    if (!late) {
        if (!a->generation || now < a->sampled) return false;
        t->accepted[t->eligible - t->missed] = (now - a->sampled) * 1000;
    } else {
        t->missed++;
        if (!a->generation) t->unsent++;
    }
    t->eligible++;
    if (t->adaptive) {
        const uint32_t before = t->lead.value;
        observe(&t->lead, a->generation, late);
        if (t->lead.value > t->highest) t->highest = t->lead.value;
        t->raises += t->lead.value > before;
        t->decreases += t->lead.value < before;
    }
    return true;
}

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "input lead: %s\n", #expr); return false; } } while (0)

bool cr_lead_cases(void)
{
    const cr_arrival trace[] = {
        {.kind = CR_INPUT, .tick = 1}, {.kind = CR_INPUT, .tick = 1},
        {.kind = CR_INPUT, .tick = 2}, {.kind = CR_INPUT, .tick = 3},
        {.kind = CR_INPUT, .tick = 4}, {.kind = CR_INPUT, .tick = 5},
        {.kind = CR_INPUT, .tick = 90, .at = 89 * CR_STEP},
        {.kind = CR_INPUT, .tick = 90, .at = 107 * CR_STEP},
        {.kind = CR_INPUT, .tick = 122, .at = 120 * CR_STEP}
    };
    cr_timing t = {0};
    cr_timing_init(&t, trace, sizeof trace / sizeof trace[0], 0, true, true);
    cr_timing_attach(&t, 0);
    cr_timing_sample(&t, 0, 6, 1);
    for (uint32_t i = 1; i <= 4; i++) cr_timing_send(&t, i);
    for (uint32_t i = 0; i <= 3; i++) CHECK(cr_timing_close(&t, i, true, 2));
    CHECK(t.lead.value == 7 && t.eligible == 3 && t.missed == 3);
    cr_timing_send(&t, 4); // A duplicate must not change its generation.
    CHECK(cr_timing_close(&t, 4, true, 2) && !t.lead.recent);
    CHECK(cr_timing_close(&t, 5, true, 2) && t.unsent == 1 && !t.lead.recent);
    CHECK(cr_timing_close(&t, 90, true, 2) && cr_timing_close(&t, 122, true, 2) && t.eligible == 5);
    cr_timing_attach(&t, 123);
    CHECK(t.lead.value == CR_SEND_LEAD && !t.lead.recent && !t.lead.clean);
    // Let isolated misses age out. Two consecutive bursts of pressure then
    // a sustained recovery must stay inside the lead bounds.
    for (uint32_t i = 0; i < 80; i++) observe(&t.lead, t.lead.generation, i % 16 == 0);
    CHECK(t.lead.value == CR_SEND_LEAD);
    for (uint32_t i = 0; i < 48; i++) observe(&t.lead, t.lead.generation, true);
    CHECK(t.lead.value == CR_MAX_LEAD);
    for (uint32_t i = 0; i < 47; i++) observe(&t.lead, t.lead.generation, false);
    CHECK(t.lead.value == CR_MAX_LEAD);
    observe(&t.lead, t.lead.generation, false);
    CHECK(t.lead.value == CR_MAX_LEAD - 1);
    for (uint32_t i = 0; i < 500; i++) observe(&t.lead, t.lead.generation, false);
    CHECK(t.lead.value == CR_MIN_LEAD);
    return true;
}

static int by_delay(const void *left, const void *right)
{
    const double a = *(const double *)left, b = *(const double *)right;
    return (a > b) - (a < b);
}

int cr_timing_json(cr_timing *t, char *out, size_t capacity)
{
    const uint32_t n = t->eligible - t->missed;
    qsort(t->accepted, n, sizeof *t->accepted, by_delay);
    return snprintf(out, capacity,
        "\"adaptive\":%s,\"eligible\":%u,\"missed\":%u,\"unsent\":%u,\"meanLead\":%.2f,"
        "\"highestLead\":%u,\"finalLead\":%u,\"raises\":%u,\"decreases\":%u,\"p50Ms\":%.2f,\"p95Ms\":%.2f",
        t->adaptive ? "true" : "false", t->eligible, t->missed, t->unsent,
        t->live ? (double)t->total / t->live : 0, t->highest, t->lead.value, t->raises, t->decreases,
        n ? t->accepted[(n - 1u) / 2u] : 0, n ? t->accepted[(95u * n - 1u) / 100u] : 0);
}
