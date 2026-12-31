// Links in the ways that once broke them: with link_test.c's game and link_more.purr's. FIRST, GAMES or MAPS (environment variables) say
// which random ones and how many, and TIMES=1 runs those that time things, which only print
#include "link_test.c"
#include "purr/intake.h"

static More *more(Mores what, int who)
{
    More *m = (More *)purr_list_add(&w.Moring.all, sizeof(More), PURR_WHERE_Moring);
    m->what = what;
    m->who = who;
    m->of = -1;
    return m;
}

// All of a match but what's [Native], and the memory that's in: its hash has how that is laid out too
static uint64_t hash_of_the_rest(const purr_world *from)
{
    static purr_world copy;
    purr_world_copy(&copy, from);
    memset(&copy.Navigation_LinkIsles, 0, sizeof copy.Navigation_LinkIsles);
    memset(&copy.Navigation_LinkWays, 0, sizeof copy.Navigation_LinkWays);
    memset(&copy.Navigation_CutPlaces, 0, sizeof copy.Navigation_CutPlaces);
    memset(&copy.Navigation_CutMeshes, 0, sizeof copy.Navigation_CutMeshes);
    static const uint32_t NATIVE[] = {PURR_WHERE_Navigation_LinkIsles, PURR_WHERE_Navigation_LinkWays, PURR_WHERE_Navigation_CutPlaces, PURR_WHERE_Navigation_CutMeshes};
    for (int i = 0; i < 4; i++) {
        purr_heap *heap = purr_heaps_of(&copy.heap, NATIVE[i] >> PURR_WHERE_HEAP_SHIFT);
        purr_heap_free(heap);
        memset(heap, 0, sizeof *heap);
    }
    return purr_world_hash(&copy);
}

// What's [Native] gone from a match, as for one who joined just now and isn't sent it
static void bare_now(purr_world *of)
{
    memset(&of->Navigation_LinkIsles, 0, sizeof of->Navigation_LinkIsles);
    memset(&of->Navigation_LinkWays, 0, sizeof of->Navigation_LinkWays);
    memset(&of->Navigation_CutPlaces, 0, sizeof of->Navigation_CutPlaces);
    memset(&of->Navigation_CutMeshes, 0, sizeof of->Navigation_CutMeshes);
    static const uint32_t NATIVE[] = {PURR_WHERE_Navigation_LinkIsles, PURR_WHERE_Navigation_LinkWays, PURR_WHERE_Navigation_CutPlaces, PURR_WHERE_Navigation_CutMeshes};
    for (int i = 0; i < 4; i++) {
        purr_heap *heap = purr_heaps_of(&of->heap, NATIVE[i] >> PURR_WHERE_HEAP_SHIFT);
        purr_heap_free(heap);
        memset(heap, 0, sizeof *heap);
    }
}

static bool same_without_native(const purr_world *a, const purr_world *b) { return hash_of_the_rest(a) == hash_of_the_rest(b); }

// Lists are read from and added to the match that's used
static void use(purr_world *world) { purr_text_use(&world->heap, NULL); }

// Does something in another match as it's done in this one
static void there_too(purr_world *other, void (*does)(void))
{
    static purr_world mine;
    purr_world_copy(&mine, &w);
    purr_world_copy(&w, other);
    use(&w);
    does();
    purr_world_copy(other, &w);
    purr_world_copy(&w, &mine);
    use(&w);
    does();
}

typedef struct { int count; float length[64]; int status[64]; purr_float3 corners[64][64]; int many[64]; } Answers;
static void answers_of(purr_world *world, Answers *to)
{
    use(world);
    memset(to, 0, sizeof *to);
    to->count = purr_list_count(world->Log.answers);
    for (int i = 0; i < to->count && i < 64; i++) {
        const Answer *a = (const Answer *)purr_list_at(world->Log.answers, i, sizeof(Answer));
        to->length[i] = a->length;
        to->status[i] = a->status;
        to->many[i] = purr_list_count(a->corners);
        for (int k = 0; k < to->many[i] && k < 64; k++) to->corners[i][k] = *(const purr_float3 *)purr_list_at(a->corners, k, sizeof(purr_float3));
    }
}
static bool really_same_answers(purr_world *a, purr_world *b)
{
    static Answers x, y;
    answers_of(b, &y);
    answers_of(a, &x);
    return memcmp(&x, &y, sizeof x) == 0;
}

static void link_comes(void) { link_on(10, at3(4.5f, 0, 2), at3(8.5f, 4, 2)); }
static void asks_over(void) { ask(at3(-4, 0, -3), at3(17, 4, -3)); }

// One who joins without what's [Native], before there's any link
PURR_TEST(break_joins_before_the_first_link)
{
    static purr_world bare;
    two_floors();
    run(5);
    purr_world_copy(&bare, &w);
    bare.Setup.loses = true;
    purr_world_tick(&bare);
    run(1);
    PURR_CHECK(same_without_native(&w, &bare));
    there_too(&bare, link_comes);
    int apart_at = -1;
    for (int t = 0; t < 5 && apart_at < 0; t++) {
        purr_world_tick(&w);
        purr_world_tick(&bare);
        if (!same_without_native(&w, &bare)) apart_at = t;
    }
    if (apart_at >= 0) printf("    not the same in tick %d after the link came\n", apart_at);
    PURR_CHECK(apart_at < 0);
    // What it finds
    there_too(&bare, asks_over);
    purr_world_tick(&bare);
    printf("    the one who joined:"), show((const Answer *)purr_list_at(bare.Log.answers, 0, sizeof(Answer)));
    run(1);
    printf("    the one who was there:"), show(answer(0));
    PURR_CHECK(really_same_answers(&w, &bare));
    purr_world_free(&w);
    purr_world_free(&bare);
}

// A link that's taken away and put on again elsewhere in one tick
PURR_TEST(break_put_on_again_in_one_tick)
{
    for (int k = 0; k < 2; k++) {
        two_floors();
        link_on(10, FROM, INTO);
        run(2);
        unit(Acts_Agent, 50, at3(-4, 0, 2), at3(12, 4, 2));
        run(5);
        More *m = more(Mores_Relink, 10);
        m->link = info(at3(4.5f, 0, -4), at3(8.5f, 4, -4));
        run(2);
        printf("    %d ways, ", ways()), show_unit(50);
        until(50, true, 300);
        const Seen *s = seen(50);
        printf("    got on at (%.2f %.2f %.2f) for (%.2f %.2f %.2f) to (%.2f %.2f %.2f)\n", (double)s->at.x, (double)s->at.y, (double)s->at.z, (double)s->by.from.x, (double)s->by.from.y, (double)s->by.from.z, (double)s->by.to.x, (double)s->by.to.y, (double)s->by.to.z);
        PURR_CHECK(s->on && fabsf(s->at.z + 4) < 1.2f);
        purr_world_free(&w);
        break;
    }
}

PURR_TEST(break_lists_in_one_tick)
{
    two_floors();
    act(Acts_Go, 10);
    run(1);
    link_in(act(Acts_Links, 10), FROM, INTO);
    run(2);
    PURR_CHECK(ways() == 2);
    // None and then one: the last word is one
    More *m = more(Mores_Relist, 10);
    Info *i = (Info *)purr_list_add(&m->links, sizeof(Info), PURR_WHERE_Moring);
    *i = info(at3(4.5f, 0, -4), at3(8.5f, 4, -4));
    run(3);
    printf("    none, then one: %d ways\n", ways());
    PURR_CHECK(ways() == 2);
    purr_world_free(&w);
    // One and then none: the last word is none
    two_floors();
    act(Acts_Go, 10);
    run(1);
    m = more(Mores_Unlist, 10);
    i = (Info *)purr_list_add(&m->links, sizeof(Info), PURR_WHERE_Moring);
    *i = info(at3(4.5f, 0, -4), at3(8.5f, 4, -4));
    run(3);
    printf("    one, then none: %d ways\n", ways());
    PURR_CHECK(ways() == 0);
    purr_world_free(&w);
}

// Ground with links of its bake's that moves and turns: who lacks what's [Native] works out where they are as the others have them
PURR_TEST(break_joins_where_baked_ground_moves)
{
    static purr_world bare;
    ledges();
    to(Acts_Go, 100, at3(0.5f, 0, 0.3f));
    to(Acts_Turn, 100, at3(0, 0.13f, 0));
    run(100);
    for (int q = 0; q < 6; q++) ask(at3(4 + (float)q, 3, 1), at3(7, 0, 12 - (float)q));
    w.Setup.keeps = true;
    run(1);
    purr_world_copy(&bare, &w);
    bare.Setup.loses = true;
    purr_world_tick(&bare);
    purr_world_tick(&w);
    int apart_at = -1;
    for (int t = 0; t < 100 && apart_at < 0; t++) {
        purr_world_tick(&w);
        purr_world_tick(&bare);
        const bool answers = really_same_answers(&w, &bare), all = same_without_native(&w, &bare);
        if (answers && all) continue;
        apart_at = t;
        printf("    not the same in tick %d after that: answers %d, all %d\n", apart_at, answers, all);
    }
    if (apart_at >= 0) {
        use(&w);
        const purr_float3 a = ((const Way *)purr_list_at(w.Navigation_LinkWays.all, 1, sizeof(Way)))->at;
        use(&bare);
        const purr_float3 b = ((const Way *)purr_list_at(bare.Navigation_LinkWays.all, 1, sizeof(Way)))->at;
        printf("    where the second way begins: (%.9g %.9g %.9g) and (%.9g %.9g %.9g)\n", (double)a.x, (double)a.y, (double)a.z, (double)b.x, (double)b.y, (double)b.z);
        for (int q = 0; q < 6; q++) {
            use(&w), show(answer(q));
            use(&bare), show((const Answer *)purr_list_at(bare.Log.answers, q, sizeof(Answer)));
        }
    }
    PURR_CHECK(apart_at < 0);
    purr_world_free(&w);
    purr_world_free(&bare);
}

// One who's told to stand still where a link that one goes over at a time begins keeps nobody from it
PURR_TEST(break_stopped_before_a_single_link)
{
    for (int k = 0; k < 3; k++) {
        two_floors();
        link_on(10, FROM, INTO)->single = true;
        unit(Acts_Agent, 49, at3(3.5f, 0, 2), RIGHT);
        unit(Acts_Agent, 50, at3(2, 0, 2), RIGHT);
        unit(Acts_Agent, 51, at3(1, 0, 3), RIGHT);
        run(3);
        // The second comes to it as the first is on it, and waits
        for (int t = 0; t < 300 && seen(50)->waits < 0; t++) run(1);
        PURR_CHECK(seen(50)->waits >= 0);
        if (k == 1) act(Acts_Stop, 50);
        if (k == 2) to(Acts_Speed, 50, at3(0, 0, 0));
        run(1000);
        printf("    %s:\n", k == 0 ? "all go" : k == 1 ? "the second is stopped" : "the second has no speed");
        show_unit(49), show_unit(50), show_unit(51);
        // (One with no speed gets on it and stays there, as Unity's does)
        PURR_CHECK(k == 2 || apart(seen(51)->at, RIGHT) < 1.5f);
        purr_world_free(&w);
    }
}

// One link goes and another comes in the same place, in the same tick
PURR_TEST(break_another_link_in_the_same_place)
{
    two_floors();
    link_on(10, FROM, INTO);
    run(2);
    unit(Acts_Agent, 50, at3(-4, 0, 2), at3(12, 4, 2));
    run(20);
    act(Acts_Destroy, 10);
    link_on(11, FROM, INTO)->single = true;
    run(3);
    const Seen *s = seen(50);
    printf("    %d ways, ", ways()), show_unit(50);
    const Way *way = (const Way *)purr_list_at(w.Navigation_LinkWays.all, 0, sizeof(Way));
    PURR_CHECK(ways() == 2 && way->single && s->after.any && s->after.single && memcmp(&way->link, &s->after.link, sizeof way->link) == 0);
    purr_world_free(&w);
}

// ---------------------------------------------------------------- random games

static purr_float3 anywhere(void)
{
    // (Mostly on the floors, some off them)
    const int f = (int)dice(0, 4);
    return at3((float)f * 13 + dice(-6, 6), (float)(f % 2) * 4 + (dice(0, 1) < 0.1f ? 1.5f : 0), dice(-6, 6));
}

static Info some_link(void)
{
    const int f = (int)dice(0, 4), g = dice(0, 1) < 0.2f ? f : (f + 1) % 4;
    Info i = info(at3((float)f * 13 + dice(-5.5f, 5.5f), (float)(f % 2) * 4, dice(-5.5f, 5.5f)), at3((float)g * 13 + dice(-5.5f, 5.5f), (float)(g % 2) * 4, dice(-5.5f, 5.5f)));
    i.bothWays = dice(0, 1) < 0.7f;
    i.width = dice(0, 1) < 0.3f ? dice(0.2f, 5) : 0;
    i.single = dice(0, 1) < 0.4f;
    i.cost = dice(0, 1) < 0.3f ? dice(0, 1) : dice(1, 2);
    i.entering = dice(0, 1) < 0.2f ? dice(0, 5) : 0;
    i.enabled = dice(0, 1) < 0.9f;
    i.follows = dice(0, 1) < 0.8f;
    i.endFalls = dice(0, 1) < 0.1f ? 5 : 0;
    i.mask = dice(0, 1) < 0.1f ? 2 : -1;
    if (dice(0, 1) < 0.2f) i.rise = (purr_optional_float){.ok = true, .value = dice(0, 1)};
    return i;
}

static void floor_now(int f)
{
    Plan *plan = floor_at(f, at3((float)f * 13, (float)(f % 2) * 4, 0), -5, -5, 10, 10, f == 1 ? 10 : f == 2 ? 5 : 2);
    if (f == 3) *(purr_float4 *)purr_list_add(&plan->dear, sizeof(purr_float4), PURR_WHERE_Setup) = (purr_float4){-3, -3, 4, 6};
}

static int env(const char *of, int otherwise);
static void setup_random(uint32_t seed)
{
    dice_state = seed * 7919u + 13;
    begin();
    for (int f = 0; f < 4; f++) floor_now(f);
    if (!env("NONE", 0)) {
        link_on(9, at3(4.5f, 0, 0), at3(8.5f, 4, 0));
        for (int k = 0; k < 6; k++) {
            Act *a = act(Acts_Link, 10 + k);
            a->link = some_link();
        }
    }
    for (int k = 0; k < 3; k++) to(Acts_Place, 20 + k, at3(0, 0, 0));
    for (int k = 0; k < 3; k++) to(Acts_Place, 30 + k, anywhere());
    for (int k = 0; k < 12; k++) {
        Walks *u = unit(Acts_Agent, 50 + k, anywhere(), anywhere());
        u->own = k == 1 || k == 2;
        u->carried = k == 2;
        u->still = k == 3;
        u->chases = k == 4;
        u->mask = k == 5 ? 1 : -1;
    }
    for (int k = 0; k < 3; k++) unit(Acts_Follower, 62 + k, anywhere(), anywhere());
    for (int k = 0; k < 3; k++) {
        Walks *u = unit(Acts_Strider, 65 + k, anywhere(), anywhere());
        u->leaps = k > 0;
        u->falls = k == 2 ? 0.5f : 1;
    }
}

static int env(const char *of, int otherwise);
static int wild = 100; // how many in a hundred of the ticks something happens in

static void random_acts(uint32_t seed, int tick)
{
    dice_state = (seed * 7919u + (uint32_t)tick) * 2654435761u + 77;
    dice(0, 1), dice(0, 1);
    if (env("FLICKS", 0)) {
        for (int k = 9; k < 16; k++)
            if (dice(0, 100) < (float)env("FLICKS", 0)) act(dice(0, 1) < 0.5f ? Acts_Close : Acts_Open, k);
    }
    if (dice(0, 100) > (float)wild) return;
    const int count = (int)dice(0, 4);
    for (int k = 0; k < count; k++) {
        const int link = 10 + (int)dice(0, 6), agent = 50 + (int)dice(0, 12), any = 50 + (int)dice(0, 18), floor = (int)dice(0, 4);
        switch ((int)dice(0, 34)) {
        case 0: case 1: act(Acts_Link, link)->link = some_link(); break;
        case 2: {
            Act *a = act(Acts_Links, 20 + (int)dice(0, 3));
            const int n = (int)dice(0, 4);
            for (int i = 0; i < n; i++) *(Info *)purr_list_add(&a->links, sizeof(Info), PURR_WHERE_Setup) = some_link();
            break;
        }
        case 3: act(Acts_Unlink, link); break;
        case 4: act(Acts_Destroy, link); break;
        case 5: act(Acts_Off, link); break;
        case 6: act(Acts_On, link); break;
        case 7: act(Acts_Close, link); break;
        case 8: act(Acts_Open, link); break;
        case 9: to(Acts_Go, link, at3(dice(-1, 1), dice(-0.3f, 0.3f), dice(-1, 1))); break;
        case 10: to(Acts_Go, link, at3(0, 0, 0)); break;
        case 11: to(Acts_Go, floor, at3(dice(-1, 1), dice(-0.3f, 0.3f), dice(-1, 1))); break;
        case 12: to(Acts_Go, floor, at3(0, 0, 0)); break;
        case 13: to(Acts_Turn, floor, at3(0, dice(-0.5f, 0.5f), 0)); break;
        case 14: to(Acts_Place, floor, at3((float)floor * 13, (float)(floor % 2) * 4, 0)); break;
        case 15: case 16: to(Acts_Box, 30 + (int)dice(0, 3), at3(dice(0.3f, 4), 2, dice(0.3f, 4))); break;
        case 17: to(Acts_Place, 30 + (int)dice(0, 3), anywhere()); break;
        case 18: to(Acts_Go, 30 + (int)dice(0, 3), at3(dice(-1, 1), 0, dice(-1, 1))); break;
        case 19: case 20: case 21: act(Acts_Send, any)->goal = anywhere(); break;
        case 22: act(Acts_Reset, agent); break;
        case 23: to(Acts_Warp, agent, anywhere()); break;
        case 24: act(dice(0, 1) < 0.3f ? Acts_Disable : Acts_Enable, agent); break;
        case 25: act(dice(0, 1) < 0.3f ? Acts_Stop : Acts_Resume, agent); break;
        case 26: to(Acts_Speed, agent, at3(dice(0, 1) < 0.1f ? 0 : dice(1, 8), 0, 0)); break;
        case 27: act(dice(0, 1) < 0.5f ? Acts_Own : Acts_Auto, agent); break;
        case 28: to(Acts_Move, agent, at3(dice(-1, 1), 0, dice(-1, 1))); break;
        case 29: act(Acts_Complete, agent); break;
        case 30: act(Acts_Close, agent); break;
        case 31: act(Acts_Open, agent); break;
        case 32: act(dice(0, 1) < 0.5f ? Acts_Off : Acts_On, dice(0, 1) < 0.3f ? floor : any); break;
        case 33: if (dice(0, 1) < 0.5f) floor_now(floor); else more(Mores_Relink, link)->link = some_link(); break;
        }
    }
}

// (A floor that's given again is one more object with that id: things find the first)
static int env(const char *of, int otherwise) { const char *s = getenv(of); return s ? atoi(s) : otherwise; }

static void quiet(int kind, const char *text, const char *file, int line) { (void)kind, (void)text, (void)file, (void)line; said++; }

// What two matches know of their links, side by side
static void compare_ways(purr_world *a, purr_world *b)
{
    static Way x[256], y[256];
    static Navigation_LinkGround gx[32], gy[32];
    int n[2], gn[2], num[2], isles[2];
    for (int k = 0; k < 2; k++) {
        purr_world *of = k ? b : a;
        use(of);
        n[k] = purr_list_count(of->Navigation_LinkWays.all);
        gn[k] = purr_list_count(of->Navigation_LinkWays.grounds);
        num[k] = of->Navigation_LinkWays.number;
        isles[k] = purr_list_count(of->Navigation_LinkIsles.all);
        for (int i = 0; i < n[k] && i < 256; i++) (k ? y : x)[i] = *(const Way *)purr_list_at(of->Navigation_LinkWays.all, i, sizeof(Way));
        for (int i = 0; i < gn[k] && i < 32; i++) (k ? gy : gx)[i] = *(const Navigation_LinkGround *)purr_list_at(of->Navigation_LinkWays.grounds, i, sizeof(Navigation_LinkGround));
    }
    printf("      ways %d %d, grounds %d %d, number %d %d, isles %d %d\n", n[0], n[1], gn[0], gn[1], num[0], num[1], isles[0], isles[1]);
    for (int i = 0; i < gn[0] && i < gn[1]; i++)
        if (memcmp(&gx[i], &gy[i], sizeof gx[i]) != 0) printf("      ground %d: id %d %d\n", i, gx[i].id, gy[i].id);
    int shown = 0;
    for (int i = 0; i < n[0] && i < n[1]; i++)
        if (memcmp(&x[i], &y[i], sizeof x[i]) != 0 && shown++ < 4) {
            const Way *p = &x[i], *q = &y[i];
            printf("      way %d: index %d %d number %d %d from %d %d to %d %d triangle %d %d lands %d %d cost %.9g %.9g\n        at (%.9g %.9g %.9g) (%.9g %.9g %.9g) end (%.9g %.9g %.9g) (%.9g %.9g %.9g)\n        a (%.9g %.9g %.9g) (%.9g %.9g %.9g)\n", i, p->index, q->index, p->number, q->number, p->from, q->from, p->to, q->to, p->triangle, q->triangle, p->lands, q->lands, (double)p->cost, (double)q->cost,
                (double)p->at.x, (double)p->at.y, (double)p->at.z, (double)q->at.x, (double)q->at.y, (double)q->at.z, (double)p->end.x, (double)p->end.y, (double)p->end.z, (double)q->end.x, (double)q->end.y, (double)q->end.z,
                (double)p->a.x, (double)p->a.y, (double)p->a.z, (double)q->a.x, (double)q->a.y, (double)q->a.z);
        }
    // Those who walk
    static Seen sx[64], sy[64];
    int m[2];
    for (int k = 0; k < 2; k++) {
        purr_world *of = k ? b : a;
        use(of);
        m[k] = purr_list_count(of->Log.units);
        for (int i = 0; i < m[k] && i < 64; i++) (k ? sy : sx)[i] = *(const Seen *)purr_list_at(of->Log.units, i, sizeof(Seen));
    }
    for (int i = 0; i < m[0] && i < m[1]; i++) {
        const Seen *p = &sx[i], *q = &sy[i];
        if (p->any != q->any || p->status != q->status || p->stale != q->stale || memcmp(&p->at, &q->at, sizeof p->at) || p->remaining != q->remaining || p->on != q->on)
            printf("      unit %d: any %d %d status %d %d stale %d %d on %d %d remaining %.9g %.9g x %.9g %.9g\n", p->id, p->any, q->any, p->status, q->status, p->stale, q->stale, p->on, q->on, (double)p->remaining, (double)q->remaining, (double)p->at.x, (double)q->at.x);
    }
}

// A match by itself, one that's rolled back at random, one on threads, one who joined by all of it, and one who joined without what's [Native]
static void matches_at_random(int first, int games)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    purr_debug_log_to(quiet);
    static purr_world before, threads, joined, bare, mine;
    const purr_jobs *jobs = purr_platform_jobs();
    const int most = env("TICKS", 400), barely = env("BARE", 1);
    wild = env("WILD", 100);
    int crossed = 0;
    for (int g = first; g < first + games; g++) {
        const uint32_t seed = (uint32_t)g;
        setup_random(seed);
        run(3);
        uint32_t roll = seed * 31 + 7;
        bool in = false;
        int since = 0;
        bool bad = false;
        for (int t = 0; t < most && !bad; t++) {
            // One who joins now
            if (!in || since > 60) {
                const uint32_t size = purr_world_pack(&w, NULL, 0);
                uint8_t *bytes = malloc(size + 64);
                const uint32_t packed = purr_world_pack(&w, bytes, size + 64);
                if (!purr_world_unpack(&joined, bytes, packed)) {
                    uint64_t at = 0;
                    const char *why = purr_intake_last_refusal(&at);
                    printf("    game %d tick %d: what was packed isn't taken: %s, at %llu\n", g, t, why, (unsigned long long)at);
                    PURR_CHECK(false);
                    free(bytes);
                    break;
                }
                free(bytes);
                purr_world_copy(&bare, &w);
                bare.Setup.loses = true;
                in = true;
                since = 0;
            }
            // Ahead some ticks, and back
            roll = roll * 1664525u + 1013904223u;
            const int ahead = (roll >> 9) % 3 == 0 ? 1 + (int)((roll >> 12) % 8) : 0;
            uint64_t went[8];
            if (ahead) {
                purr_world_copy(&before, &w);
                for (int k = 0; k < ahead; k++) {
                    use(&w);
                    random_acts(seed, t + k);
                    purr_world_tick(&w);
                    went[k] = purr_world_hash(&w);
                }
                purr_world_copy(&w, &before);
            }
            for (int k = 0; k < (ahead ? ahead : 1) && !bad; k++, t += k < (ahead ? ahead : 1)) {
                use(&w);
                random_acts(seed, t);
                // (EACH: what's [Native] is worked out again in every tick)
                if (env("EACH", 0) && barely) purr_world_copy(&bare, &w), bare_now(&bare);
                purr_world_copy(&threads, &w);
                purr_world_copy(&mine, &w);
                purr_world_copy(&w, &joined);
                use(&w);
                random_acts(seed, t);
                purr_world_copy(&joined, &w);
                if (!(env("EACH", 0) && barely)) {
                    purr_world_copy(&w, &bare);
                    use(&w);
                    random_acts(seed, t);
                    purr_world_copy(&bare, &w);
                }
                purr_world_copy(&w, &mine);
                purr_world_tick(&w);
                const uint64_t hash = purr_world_hash(&w);
                purr_world_tick_on(&threads, jobs);
                purr_world_tick(&joined);
                purr_world_tick(&bare);
                since++;
                const char *what = NULL;
                if (ahead && went[k] != hash) what = "rolled back";
                else if (purr_world_hash(&threads) != hash) what = "on threads";
                else if (purr_world_hash(&joined) != hash) what = "joined";
                else if (barely && !same_without_native(&w, &bare)) what = "joined without what's native";
                if (what) {
                    printf("    game %d tick %d: not the same %s, %d after joining\n", g, t, what, since);
                    if (strstr(what, "native")) purr_world_tick(&w), purr_world_tick(&bare);
                    compare_ways(&w, what[0] == 'r' ? &before : what[0] == 'o' ? &threads : strstr(what, "native") ? &bare : &joined);
                    bad = true;
                    PURR_CHECK(false);
                }
            }
        }
        use(&w);
        run(1);
        crossed += w.Log.crossed;
        purr_world_free(&w);
    }
    printf("    %d went over links\n", crossed);
    purr_debug_log_to(NULL);
}

// (Each is a test of its own in CMakeLists.txt: they're all of this file that starts threads, and long under the thread checker)
PURR_TEST(first_match_at_random) { matches_at_random(env("FIRST", 0), env("GAMES", 1)); }
PURR_TEST(second_match_at_random) { matches_at_random(1, 1); }

// Whoever has a way gets there, and nobody jumps: links come, go, move and are cut for a while, and then all of it rests
PURR_TEST(games_everyone_gets_there)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    purr_debug_log_to(quiet);
    const int first = env("FIRST", 0), games = env("GAMES", 8), busy = env("BUSY", 600);
    int whole = 0, short_of = 0, crossed = 0;
    float most = 0;
    for (int g = first; g < first + games; g++) {
        dice_state = (uint32_t)g * 104729u + 5;
        begin();
        for (int f = 0; f < 4; f++) floor_now(f);
        static Info links[8];
        const int count = 2 + (int)dice(0, 6);
        for (int k = 0; k < count; k++) {
            links[k] = some_link();
            links[k].enabled = true;
            links[k].mask = -1;
            link_on(10 + k, links[k].start, links[k].end);
            Act *a = act(Acts_Link, 10 + k);
            a->link = links[k];
        }
        to(Acts_Place, 30, anywhere());
        to(Acts_Place, 31, anywhere());
        static purr_float3 goals[6];
        static float speed[6];
        for (int k = 0; k < 6; k++) {
            const int f = (int)dice(0, 4), h = (int)dice(0, 4);
            goals[k] = at3((float)h * 13 + dice(-4.9f, 4.9f), (float)(h % 2) * 4, dice(-4.9f, 4.9f));
            Walks *u = unit(k < 4 ? Acts_Agent : k == 4 ? Acts_Follower : Acts_Strider, 50 + k, at3((float)f * 13 + dice(-4.5f, 4.5f), (float)(f % 2) * 4, dice(-4.5f, 4.5f)), goals[k]);
            u->speed = speed[k] = dice(0, 1) < 0.2f ? dice(8, 30) : dice(1, 5);
            u->own = u->carried = k == 3;
        }
        run(3);
        for (int t = 0; t < busy; t++) {
            if (dice(0, 1) < 0.2f) {
                const int k = (int)dice(0, (float)count);
                switch ((int)dice(0, 6)) {
                case 0: act(Acts_Link, 10 + k)->link = links[k] = some_link(); links[k].enabled = true, links[k].mask = -1; break;
                case 1: act(Acts_Close, 10 + k); break;
                case 2: act(Acts_Open, 10 + k); break;
                case 3: to(Acts_Box, 30 + (k & 1), at3(dice(0.3f, 4), 2, dice(0.3f, 4))); break;
                case 4: to(Acts_Place, 30 + (k & 1), anywhere()); break;
                case 5: to(Acts_Turn, k & 3, at3(0, dice(-0.3f, 0.3f), 0)); break;
                }
            }
            run(1);
        }
        for (int k = 0; k < count; k++) {
            act(Acts_Link, 10 + k)->link = links[k];
            act(Acts_Open, 10 + k);
        }
        for (int f = 0; f < 4; f++) to(Acts_Turn, f, at3(0, 0, 0));
        to(Acts_Place, 30, at3(-100, 0, 0)), to(Acts_Place, 31, at3(-110, 0, 0));
        run(3);
        // Where each is to come to now
        static Answer ways_there[6];
        for (int k = 0; k < 6; k++) ask(seen(50 + k)->on ? seen(50 + k)->by.to : seen(50 + k)->at, goals[k]);
        run(1);
        static purr_float3 ends[6], was[6];
        static bool fine[6];
        float nearest_to[6];
        for (int k = 0; k < 6; k++) {
            ways_there[k] = *answer(k);
            fine[k] = answer(k)->status == Navigation_PathStatus_Complete;
            ends[k] = corner(answer(k), -1);
            if (env("SHOW", 0) == 50 + k) printf("  goal (%.2f %.2f %.2f) ", (double)goals[k].x, (double)goals[k].y, (double)goals[k].z), show(answer(k));
            was[k] = seen(50 + k)->at;
            send(50 + k, goals[k]);
        }
        run(1);
        for (int k = 0; k < 6; k++) was[k] = seen(50 + k)->at, nearest_to[k] = 1e9f;
        // (A slow one with a long way takes more than the 80 seconds that most have enough of)
        bool all_there = false;
        for (int t = 0; t < 4000 || (t < 8000 && !all_there); t++) {
            all_there = true;
            for (int k = 0; k < 6; k++) all_there = all_there && (!fine[k] || nearest_to[k] < 1.6f);
            run(1);
            if (env("SHOW", 0) && t % env("EVERY", 50) == 0 && t < env("UPTO", 1000)) printf("  %d", t), show_unit(env("SHOW", 0));
            for (int k = 0; k < 6; k++) {
                const Seen *s = seen(50 + k);
                nearest_to[k] = fminf(nearest_to[k], apart(s->at, ends[k])); // (the goal itself may be off ground that turned)
                const float far = apart(s->at, was[k]) - speed[k] * 0.02f;
                if (far > most) most = far;
                if (far > 0.25f || !(fabsf(s->at.x) < 1e6f)) {
                    printf("    game %d tick %d: %d went %.3f in a tick at speed %.2f\n", g, t, 50 + k, (double)(far + speed[k] * 0.02f), (double)speed[k]);
                    PURR_CHECK(false);
                }
                was[k] = s->at;
            }
        }
        for (int k = 0; k < 6; k++) {
            const float off = nearest_to[k]; // (others may push it away again)
            if (!fine[k]) {
                short_of++;
                continue;
            }
            whole++;
            // (Others may stand there)
            if (off < 1.6f) continue;
            printf("    game %d: %d has a way and isn't there, %.2f off (%.2f %.2f %.2f), links %d\n", g, 50 + k, (double)off, (double)goals[k].x, (double)goals[k].y, (double)goals[k].z, count);
            show_unit(50 + k);
            PURR_CHECK(false);
        }
        crossed += w.Log.crossed;
        purr_world_free(&w);
    }
    printf("    %d got there, %d had no way, %d went over links, at most %.3f m more than its speed in a tick\n", whole, short_of, crossed, (double)most);
    purr_debug_log_to(NULL);
}

// ---------------------------------------------------------------- who has a link that one goes over at a time

// Whatever becomes of the one that's on it, or that has just come to it, the others get over
PURR_TEST(games_whoever_has_a_single_link)
{
    static const Acts WHAT[] = {Acts_None, Acts_Destroy, Acts_Off, Acts_Warp, Acts_Disable, Acts_Reset, Acts_Send, Acts_Own, Acts_Unlink, Acts_Close};
    static const char *const SAID[] = {"nothing", "destroyed", "off", "warped", "disabled", "reset", "sent back", "told to go over by itself", "the link goes and comes", "closed and opened"};
    for (int what = 0; what < 10; what++)
        for (int own = 0; own < 2; own++)
            for (int when = -2; when < 6; when++) {
                // `when`: how many ticks after it gets on, or 4 and 5 the tick it gets off and the one after
                two_floors();
                link_on(10, FROM, INTO)->single = true;
                Walks *u = unit(Acts_Agent, 50, at3(2, 0, 2), RIGHT);
                u->own = u->carried = own;
                unit(Acts_Agent, 51, at3(0, 0, 2), RIGHT);
                unit(Acts_Agent, 52, at3(10.5f, 4, 2), LEFT);
                run(3);
                int ticks_on = 0, t = 0;
                bool done = what == 0;
                while (t < 3000 && !done) {
                    const bool on = seen(50)->on;
                    if (on) ticks_on++;
                    else if (when >= 4 && ticks_on > 0) ticks_on = -1000 - (when - 4);
                    if (when < 0 && seen(50)->waits >= 0 && t > 0) done = true;
                    if (when < 0 && apart(seen(50)->at, FROM) < 1.25f - (float)when * 0.04f) done = true;
                    if (when >= 0 && when < 4 && ticks_on == when + 1) done = true;
                    if (when >= 4 && ticks_on < 0 && ++ticks_on == -999) done = true;
                    if (!done) {
                        run(1), t++;
                        continue;
                    }
                    if (WHAT[what] == Acts_Warp) to(Acts_Warp, 50, at3(-3, 0, -4));
                    else if (WHAT[what] == Acts_Send) send(50, at3(-4, 0, 4));
                    else act(WHAT[what], WHAT[what] == Acts_Unlink || WHAT[what] == Acts_Close ? 10 : 50);
                    if (WHAT[what] == Acts_Own) seen(50);
                }
                run(what == 8 || what == 9 ? 1 : 100);
                if (what == 8) link_on(10, FROM, INTO)->single = true;
                if (what == 9) act(Acts_Open, 10);
                if (what == 7) act(Acts_Auto, 50);
                run(900);
                const bool one = apart(seen(51)->at, RIGHT) < 1.6f, two = apart(seen(52)->at, LEFT) < 1.6f;
                if (!one || !two || w.Log.busy) {
                    printf("    %s, own %d, when %d: %d %d, busy %d\n", SAID[what], own, when, one, two, w.Log.busy);
                    show_unit(50), show_unit(51), show_unit(52);
                }
                PURR_CHECK(one && two);
                purr_world_free(&w);
            }
}

static float went(int who, purr_float3 goal, int most, float *jump, int *ticks_there)
{
    purr_float3 was = seen(who)->at;
    float best = 1e9f;
    *jump = 0;
    *ticks_there = -1;
    for (int t = 0; t < most; t++) {
        run(1);
        const purr_float3 at = seen(who)->at;
        *jump = fmaxf(*jump, apart(at, was));
        was = at;
        const float off = apart(at, goal);
        if (off < best) best = off;
        if (off < 0.2f && *ticks_there < 0) *ticks_there = t;
    }
    return best;
}

// Odd links, one at a time: what one does there is printed
PURR_TEST(games_odd_links)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    static const Acts KINDS[] = {Acts_Agent, Acts_Follower, Acts_Strider};
    static const char *const SAID[] = {"closes and opens every tick", "an end on ground that turns", "both ends 0.1 m apart", "both ends in one place, by an object", "ends on corners", "ground under a part of its width",
        "a loop of one-way links", "the goal is in the air on the link", "the goal is where the link begins", "the goal is where it ends", "a link to the other side of a hole", "fast", "its object is sized by 2", "...by -1 along x", "...by 0", "leans", "both ends on one ground, a detour otherwise", "changes sides every tick", "its cost changes every tick", "a step between them of nothing", "moves a little every tick"};
    for (int what = env("WHAT", 0); what < (env("WHAT", -1) < 0 ? 21 : env("WHAT", 0) + 1); what++)
        for (int k = 0; k < 3; k++) {
            two_floors();
            purr_float3 goal = RIGHT;
            float speed = 3.5f;
            Info *i = link_on(10, FROM, INTO);
            int other = -1;
            switch (what) {
            case 1: to(Acts_Turn, 1, at3(0, 0.6f, 0)); i->start = at3(4.5f, 0, 0), i->end = at3(9, 4, 0); goal = at3(13, 4, 0); break;
            case 2: i->start = at3(0, 0, 2), i->end = at3(0.1f, 0, 2); goal = at3(4, 0, 2); break;
            case 3: i->start = at3(0, 0, 0); other = 40; to(Acts_Place, 40, at3(0, 0, 0)); goal = at3(4, 0, 2); break;
            case 4: i->start = at3(5, 0, 5), i->end = at3(8, 4, 5); break;
            case 5: i->start = at3(4.5f, 0, 5), i->end = at3(8.5f, 4, 5); i->width = 4; break;
            case 6:
                i->bothWays = false;
                link_on(11, at3(8.5f, 4, 4), at3(4.5f, 0, 4))->bothWays = false;
                break;
            case 7: goal = at3(6.5f, 2, 2); break;
            case 8: goal = FROM; break;
            case 9: goal = INTO; break;
            case 10: break;
            case 11: speed = 300; break;
            case 12: case 13: case 14: case 15:
                i->start = at3(2.25f, 0, 1), i->end = at3(4.25f, 2, 1);
                break;
            case 16: break;
            case 19: i->start = at3(1, 0, 2), i->end = at3(1, 0.0001f, 2); goal = at3(4, 0, 2); break;
            default: break;
            }
            if (other >= 0) act(Acts_None, 0), ((Act *)purr_list_at(w.Setup.acts, 1, sizeof(Act)))->other = other;
            if (what >= 12 && what <= 15) {
                run(2);
                More *m = more(what == 15 ? Mores_Lean : Mores_Scale, 10);
                m->to = what == 12 ? at3(2, 2, 2) : what == 13 ? at3(-1, 1, 1) : what == 14 ? at3(0, 0, 0) : at3(1.5708f, 0, 0);
                run(1);
            }
            Walks *u = unit(KINDS[k], 50, LEFT, goal);
            u->speed = speed;
            run(3);
            if (what == 0 || (what >= 17 && what != 19)) {
                int on = 0, searched = seen(50)->searched, met = 0;
                float jump = 0;
                purr_float3 was = seen(50)->at;
                for (int t = 0; t < 1500; t++) {
                    if (what == 0) link_on(10, FROM, INTO)->enabled = t % 2;
                    if (what == 17) *link_on(10, FROM, INTO) = t % 2 ? info(FROM, INTO) : info(INTO, FROM);
                    if (what == 18) link_on(10, FROM, INTO)->cost = 1 + (float)(t % 2);
                    if (what == 20) link_on(10, at3(FROM.x, FROM.y, 2 + 2 * sinf((float)t * 0.02f)), at3(INTO.x, INTO.y, 2 + 2 * sinf((float)t * 0.02f)));
                    run(1);
                    on += seen(50)->on;
                    jump = fmaxf(jump, apart(seen(50)->at, was));
                    was = seen(50)->at;
                }
                met = seen(50)->met;
                printf("    %s, kind %d: %.2f off, on it %d ticks, %d searches in 1500, a step of %.2f, met %d\n", SAID[what], k, (double)apart(seen(50)->at, goal), on, seen(50)->searched - searched, (double)jump, met);
            } else {
                float jump;
                int when;
                const float best = went(50, goal, 1500, &jump, &when);
                printf("    %s, kind %d: %.2f off at best, there after %d, now %.2f off, a step of %.2f, searched %d, ways %d\n", SAID[what], k, (double)best, when, (double)apart(seen(50)->at, goal), (double)jump, seen(50)->searched, ways());
            }
            show_unit(50);
            purr_world_free(&w);
        }
}

// ---------------------------------------------------------------- large ground, against an exact answer

typedef struct { purr_float3 at; float x, z, side, cell; } Wide; // a square floor: leans by x and z about `at`
typedef struct { int floor[2]; float x[2], z[2]; float cost, entering, width; bool both; purr_float3 p[2], aside; } Over;

static purr_float3 on_wide(const Wide *f, float x, float z)
{
    // (As Mores_Lean turns it: about z first, and then about x)
    const float c = cosf(f->z), s = sinf(f->z), c2 = cosf(f->x), s2 = sinf(f->x);
    const float x1 = x * c, y1 = x * s, z1 = z;
    return at3(f->at.x + x1, f->at.y + y1 * c2 - z1 * s2, f->at.z + y1 * s2 + z1 * c2);
}

#define ACROSS 41
// The least it costs, over a graph of all places a link is gone over at (each floor is a square, so one walks straight)
static double exact_wide(const Over *links, int count, int from, purr_float3 a, int where, purr_float3 b)
{
    enum { MOST = 40 * ACROSS * 2 + 2 };
    static double cost[MOST];
    static purr_float3 at[MOST];
    static int floor_of[MOST], link_of[MOST];
    static bool done[MOST];
    int n = 0;
    at[n] = a, floor_of[n] = from, link_of[n++] = -1;
    at[n] = b, floor_of[n] = where, link_of[n++] = -1;
    for (int k = 0; k < count; k++) {
        const int many = links[k].width > 0 ? ACROSS : 1;
        for (int i = 0; i < many; i++)
            for (int e = 0; e < 2; e++) {
                const float by = many > 1 ? (float)i * 2 / (ACROSS - 1) - 1 : 0;
                at[n] = at3(links[k].p[e].x + links[k].aside.x * by, links[k].p[e].y + links[k].aside.y * by, links[k].p[e].z + links[k].aside.z * by);
                floor_of[n] = links[k].floor[e];
                link_of[n++] = k;
            }
    }
    for (int i = 0; i < n; i++) cost[i] = i ? 1e30 : 0, done[i] = false;
    while (true) {
        int u = -1;
        for (int i = 0; i < n; i++)
            if (!done[i] && cost[i] < 1e29 && (u < 0 || cost[i] < cost[u])) u = i;
        if (u < 0) return -1;
        if (u == 1) return cost[1];
        done[u] = true;
        for (int i = 0; i < n; i++) {
            if (done[i] || floor_of[i] != floor_of[u]) continue;
            const double far = (double)apart(at[i], at[u]);
            if (cost[u] + far < cost[i]) cost[i] = cost[u] + far;
        }
        if (u < 2) continue;
        const Over *l = &links[link_of[u]];
        const bool back = u & 1; // (both ends of a place are side by side, the start first)
        if (back && !l->both) continue;
        const int other = u ^ 1;
        const double over = (double)apart(at[u], at[other]) * (double)l->cost + (double)l->entering;
        if (cost[u] + over < cost[other]) cost[other] = cost[u] + over;
    }
}

static float along_edge(purr_float3 p, purr_float3 middle, purr_float3 aside, float *off)
{
    const float sq = aside.x * aside.x + aside.y * aside.y + aside.z * aside.z;
    const purr_float3 d = at3(p.x - middle.x, p.y - middle.y, p.z - middle.z);
    float by = sq > 0 ? (d.x * aside.x + d.y * aside.y + d.z * aside.z) / sq : 0;
    by = fminf(fmaxf(by, -1), 1);
    *off = apart(p, at3(middle.x + aside.x * by, middle.y + aside.y * by, middle.z + aside.z * by));
    return by;
}

PURR_TEST(break_ways_over_large_ground)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    purr_debug_log_to(quiet);
    static Wide floors[5];
    static Over links[40];
    double worst = 1, sum = 0;
    int many = 0, over = 0, none = 0, bad = 0;
    const int first = env("FIRST", 0), maps = env("MAPS", 120), wide = env("WIDE", 1), lean = env("LEAN", 1);
    int hist[6] = {0}, pays = 0, unseen = 0;
    static const int ONCE[] = {5049, 5169, 5322, 5622, 9060, 11706}; // (missed a link once, that began in the next large triangle)
    for (int each = 0; each < maps + 6; each++) {
        const int map = each < maps ? first + each : ONCE[each - maps];
        dice_state = 15485863u * (uint32_t)(map + 1);
        const int f_count = 1 + map % env("FLOORS", 5), count = 1 + (int)dice(0, (float)env("LINKS", 40));
        const bool wides = wide && map % 3 == 0, leans = lean && !wides && map % 3 == 1, stacked = map % 2;
        begin();
        for (int f = 0; f < f_count; f++) {
            floors[f] = (Wide){.side = dice(8, 60)};
            floors[f].cell = floors[f].side / (float)(1 + (int)dice(0, 3));
            floors[f].at = stacked ? at3(dice(-5, 5), (float)f * 30, dice(-5, 5)) : at3((float)f * 70, dice(-2, 2), dice(-5, 5));
            if (leans) floors[f].x = dice(-0.4f, 0.4f), floors[f].z = dice(-0.4f, 0.4f);
            floor_at(f, floors[f].at, -floors[f].side / 2, -floors[f].side / 2, floors[f].side, floors[f].side, floors[f].cell);
        }
        run(2);
        for (int f = 0; f < f_count; f++) more(Mores_Lean, f)->to = at3(floors[f].x, 0, floors[f].z);
        const float free_ones = dice(0, 1) < 0.5f ? 0 : dice(0, 0.6f);
        for (int k = 0; k < count; k++) {
            Over *l = &links[k];
            *l = (Over){.both = dice(0, 1) < 0.6f};
            const float kind = dice(0, 1);
            l->cost = kind < free_ones ? (dice(0, 1) < 0.5f ? 0 : dice(0, 1)) : dice(0, 1) < 0.5f ? 1 : dice(1, 3);
            l->entering = dice(0, 1) < 0.2f ? dice(0, 20) : 0;
            for (int e = 0; e < 2; e++) {
                const int f = l->floor[e] = (int)dice(0, (float)f_count);
                const float half = floors[f].side / 2 - 0.05f;
                l->x[e] = dice(-half, half), l->z[e] = dice(-half, half);
                l->p[e] = on_wide(&floors[f], l->x[e], l->z[e]);
            }
            Info *i = link_on(100 + k, l->p[0], l->p[1]);
            i->bothWays = l->both, i->cost = l->cost, i->entering = l->entering, i->reach = 0.05f;
            if (wides && dice(0, 1) < 0.5f) {
                // (As wide as there's ground for)
                const purr_float3 d = at3(l->p[1].x - l->p[0].x, 0, l->p[1].z - l->p[0].z);
                const float far = hypotf(d.x, d.z);
                float half = dice(0.2f, 8);
                const purr_float3 across = at3(d.z / far, 0, -d.x / far);
                for (int e = 0; e < 2; e++) {
                    const float edge = floors[l->floor[e]].side / 2 - 0.02f;
                    for (int side = -1; side <= 1; side += 2)
                        while (half > 0.05f && (fabsf(l->x[e] + across.x * half * (float)side) > edge || fabsf(l->z[e] + across.z * half * (float)side) > edge)) half *= 0.9f;
                }
                if (half > 0.05f) {
                    l->width = half * 2;
                    l->aside = at3(across.x * half, 0, across.z * half);
                    i->width = l->width;
                }
            }
        }
        run(2);
        static int from[16], where[16];
        static purr_float3 a[16], b[16];
        for (int q = 0; q < 16; q++) {
            from[q] = (int)dice(0, (float)f_count), where[q] = (int)dice(0, (float)f_count);
            const float h = floors[from[q]].side / 2 - 0.05f, h2 = floors[where[q]].side / 2 - 0.05f;
            a[q] = on_wide(&floors[from[q]], dice(-h, h), dice(-h, h));
            b[q] = on_wide(&floors[where[q]], dice(-h2, h2), dice(-h2, h2));
            ask(a[q], b[q]);
        }
        run(1);
        for (int q = 0; q < 16; q++) {
            const Answer *r = answer(q);
            const double best = exact_wide(links, count, from[q], a[q], where[q], b[q]);
            if (best < 0) {
                none++;
                if (r->status != Navigation_PathStatus_Partial) {
                    printf("    map %d %d: there's no way, and it says %d\n", map, q, r->status);
                    PURR_CHECK(false);
                }
                continue;
            }
            if (r->status != Navigation_PathStatus_Complete) {
                printf("    map %d %d: a way of %.3f isn't found, %d floors %d links\n", map, q, best, f_count, count), show(r);
                PURR_CHECK(false);
                continue;
            }
            double cost = 0;
            for (int i = 1; i < purr_list_count(r->corners); i++) {
                const purr_float3 p = corner(r, i - 1), n = corner(r, i);
                double step = 1e30;
                // (On one floor that's flat or leans, both are in its plane)
                for (int f = 0; f < f_count; f++) {
                    const purr_float3 o = floors[f].at, x = on_wide(&floors[f], 1, 0), z = on_wide(&floors[f], 0, 1);
                    const purr_float3 ux = at3(x.x - o.x, x.y - o.y, x.z - o.z), uz = at3(z.x - o.x, z.y - o.y, z.z - o.z);
                    const purr_float3 up = at3(uz.y * ux.z - uz.z * ux.y, uz.z * ux.x - uz.x * ux.z, uz.x * ux.y - uz.y * ux.x);
                    const float p_off = (p.x - o.x) * up.x + (p.y - o.y) * up.y + (p.z - o.z) * up.z, n_off = (n.x - o.x) * up.x + (n.y - o.y) * up.y + (n.z - o.z) * up.z;
                    const float half = floors[f].side / 2 + 0.01f;
                    const float px = (p.x - o.x) * ux.x + (p.y - o.y) * ux.y + (p.z - o.z) * ux.z, pz = (p.x - o.x) * uz.x + (p.y - o.y) * uz.y + (p.z - o.z) * uz.z;
                    const float nx = (n.x - o.x) * ux.x + (n.y - o.y) * ux.y + (n.z - o.z) * ux.z, nz = (n.x - o.x) * uz.x + (n.y - o.y) * uz.y + (n.z - o.z) * uz.z;
                    if (fabsf(p_off) < 0.01f && fabsf(n_off) < 0.01f && fabsf(px) < half && fabsf(pz) < half && fabsf(nx) < half && fabsf(nz) < half) step = (double)apart(p, n);
                }
                for (int k = 0; k < count; k++)
                    for (int e = 0; e < (links[k].both ? 2 : 1); e++) {
                        float o1, o2;
                        const float b1 = along_edge(p, links[k].p[e], links[k].aside, &o1), b2 = along_edge(n, links[k].p[e ^ 1], links[k].aside, &o2);
                        if (o1 > 0.01f || o2 > 0.01f || fabsf(b1 - b2) * links[k].width > 0.05f) continue;
                        const double c = (double)apart(p, n) * links[k].cost + links[k].entering;
                        if (c < step) step = c, over++;
                    }
                if (step > 1e29) {
                    printf("    map %d %d: from (%.3f %.3f %.3f) to (%.3f %.3f %.3f) is no floor and no link\n", map, q, (double)p.x, (double)p.y, (double)p.z, (double)n.x, (double)n.y, (double)n.z);
                    PURR_CHECK(false);
                    step = 0;
                }
                if (i > 1 && apart(p, n) < 1e-4f) {
                    printf("    map %d %d: a corner is there twice, %g apart\n", map, q, (double)apart(p, n));
                    PURR_CHECK(false);
                }
                cost += step;
            }
            const double ratio = best > 0.05 ? cost / best : 1;
            if (ratio < 0.995) printf("    map %d %d: %.3f is less than the exact %.3f\n", map, q, cost, best), show(r);
            if (ratio > worst) worst = ratio;
            if (from[q] == where[q] && (double)apart(a[q], b[q]) > best * 1.1) {
                pays++;
                if (cost > (double)apart(a[q], b[q]) * 0.999) unseen++;
            }
            hist[ratio < 1.001 ? 0 : ratio < 1.01 ? 1 : ratio < 1.05 ? 2 : ratio < 1.2 ? 3 : ratio < 1.5 ? 4 : 5]++;
            if (env("DUMP", 0) && ratio > (double)env("DUMP", 0) / 100) {
                printf("    map %d %d: %.2f\n", map, q, ratio);
                for (int f = 0; f < f_count; f++) printf("      floor %d at (%.2f %.2f %.2f) side %.2f cell %.2f\n", f, (double)floors[f].at.x, (double)floors[f].at.y, (double)floors[f].at.z, (double)floors[f].side, (double)floors[f].cell);
                for (int k = 0; k < count; k++) printf("      link (%.2f %.2f %.2f) (%.2f %.2f %.2f) both %d cost %.2f entering %.2f\n", (double)links[k].p[0].x, (double)links[k].p[0].y, (double)links[k].p[0].z, (double)links[k].p[1].x, (double)links[k].p[1].y, (double)links[k].p[1].z, links[k].both, (double)links[k].cost, (double)links[k].entering);
            }
            if (ratio > 1.05 && bad++ < env("SAY", 6)) printf("    map %d %d: %.3f where %.3f is the least (%.2f), %d floors %d links%s%s\n", map, q, cost, best, ratio, f_count, count, wides ? ", wide" : leans ? ", leaning" : "", free_ones > 0 ? ", some cheap" : ""), show(r);
            sum += ratio;
            many++;
        }
        purr_world_free(&w);
    }
    printf("    on one floor links save a tenth or more of %d ways, and %d of those walk all the same\n", pays, unseen);
    printf("    %d ways, %.4f of the exact ones on the whole and %.3f at worst; within 0.1%% %d, 1%% %d, 5%% %d, 20%% %d, 50%% %d, more %d; %d links, %d with no way\n", many, sum / many, worst, hist[0], hist[1], hist[2], hist[3], hist[4], hist[5], over, none);
    PURR_CHECK(worst < 1.1 && sum / many < 1.002 && pays > 0 && unseen == 0);
    purr_debug_log_to(NULL);
}

// More links that cost less than walking than there's time to go by each of, on small triangles and on large ones
PURR_TEST(break_ways_among_many_cheap_links)
{
    static Over links[1000];
    static const int MANY[] = {70, 300, 1000};
    static const float COST[] = {0, 0.5f, 0.9f};
    double worst = 1, sum = 0;
    int many = 0;
    for (int k = 0; k < 18; k++) {
        const int count = MANY[k % 3];
        const float cost = COST[k / 3 % 3], cell = k < 9 ? 1 : 25;
        dice_state = 7919u * (uint32_t)(k + 1);
        begin();
        floor_at(0, at3(0, 0, 0), -50, -50, 100, 100, cell);
        for (int i = 0; i < count; i++) {
            Over *l = &links[i];
            *l = (Over){.cost = cost, .both = true};
            for (int e = 0; e < 2; e++) l->p[e] = at3(dice(-49, 49), 0, dice(-49, 49));
            link_on(100 + i, l->p[0], l->p[1])->cost = cost;
        }
        run(2);
        purr_float3 a[8], b[8];
        for (int q = 0; q < 8; q++) {
            a[q] = at3(dice(-49, 49), 0, dice(-49, 49)), b[q] = at3(dice(-49, 49), 0, dice(-49, 49));
            ask(a[q], b[q]);
        }
        run(1);
        for (int q = 0; q < 8; q++) {
            const Answer *r = answer(q);
            const double best = exact_wide(links, count, 0, a[q], 0, b[q]);
            PURR_CHECK(r->status == Navigation_PathStatus_Complete);
            double got = 0;
            for (int i = 1; i < purr_list_count(r->corners); i++) {
                const purr_float3 p = corner(r, i - 1), n = corner(r, i);
                double step = (double)apart(p, n);
                for (int w2 = 0; w2 < count; w2++)
                    for (int e = 0; e < 2; e++)
                        if (apart(p, links[w2].p[e]) < 0.01f && apart(n, links[w2].p[e ^ 1]) < 0.01f) step = fmin(step, (double)(apart(p, n) * cost));
                got += step;
            }
            const double ratio = best > 0.05 ? got / best : 1;
            if (ratio > env("OVER", 110) * 0.01) printf("    %d links that cost %.1f, %g m squares: %.3f where %.3f is the least\n", count, (double)cost, (double)cell, got, best);
            worst = fmax(worst, ratio), sum += ratio, many++;
        }
        purr_world_free(&w);
    }
    printf("    %d ways, %.4f of the exact ones on the whole and %.3f at worst\n", many, sum / many, worst);
    PURR_CHECK(worst < 1.2 && sum / many < 1.02);
}

// One floor of 40 m by 40 in 8 triangles, with a teleporter that costs nothing: 14 m by that, and 28 m on foot
PURR_TEST(break_a_teleporter_in_large_triangles)
{
    begin();
    floor_at(0, at3(70, 0, 0), -20, -20, 40, 40, 20);
    link_on(10, at3(56, 0, 2), at3(75, 0, -18))->cost = 0;
    run(2);
    const Answer *a = asks(at3(77, 0, -10), at3(51, 0, -0.5f));
    show(a);
    PURR_CHECK(a->status == Navigation_PathStatus_Complete && past(a, at3(75, 0, -18)) && past(a, at3(56, 0, 2)));
    purr_world_free(&w);
}

// ---------------------------------------------------------------- ground of which some costs more, against ways put together from those with no links

typedef struct { purr_float3 at; float side, cell, price; purr_float4 dear[3]; int dears; purr_float4 shut[3]; int shuts; } Dear;

static bool in_any(const purr_float4 *all, int count, float x, float z, float in)
{
    for (int i = 0; i < count; i++)
        if (x > all[i].x + in && x < all[i].x + all[i].z - in && z > all[i].y + in && z < all[i].y + all[i].w - in) return true;
    return false;
}

// What a metre costs somewhere: along the edge of what costs more it's as beside it, unless there's no ground beside it
static double price_at(const Dear *f, float x, float z)
{
    if (!in_any(f->dear, f->dears, x, z, -0.03f)) return 1;
    for (int k = 0; k < 4; k++) {
        const float nx = x + (k == 0 ? 0.06f : k == 1 ? -0.06f : 0), nz = z + (k == 2 ? 0.06f : k == 3 ? -0.06f : 0);
        if (fabsf(nx) < f->side / 2 && fabsf(nz) < f->side / 2 && !in_any(f->shut, f->shuts, nx, nz, 0) && !in_any(f->dear, f->dears, nx, nz, 0)) return 1;
    }
    return (double)f->price;
}

static double walk_cost(const Dear *f, purr_float3 p, purr_float3 n)
{
    // (From one line between two squares to the next)
    double at[512];
    int count = 0;
    at[count++] = 0, at[count++] = 1;
    const double p2[2] = {p.x - f->at.x, p.z - f->at.z}, n2[2] = {n.x - f->at.x, n.z - f->at.z};
    for (int k = 0; k < 2; k++)
        for (float line = -f->side / 2; line <= f->side / 2 + 0.01f; line += f->cell) {
            const double s = (line - p2[k]) / (n2[k] - p2[k]);
            if (s > 0 && s < 1 && count < 512) at[count++] = s;
        }
    for (int i = 1; i < count; i++)
        for (int j = i; j > 0 && at[j] < at[j - 1]; j--) { const double t = at[j]; at[j] = at[j - 1]; at[j - 1] = t; }
    double cost = 0;
    const double far = (double)apart(p, n);
    for (int i = 1; i < count; i++) {
        const double mid = (at[i] + at[i - 1]) / 2, x = p2[0] + (n2[0] - p2[0]) * mid, z = p2[1] + (n2[1] - p2[1]) * mid;
        cost += (at[i] - at[i - 1]) * far * price_at(f, (float)x, (float)z);
    }
    return cost;
}

static double path_cost(const Dear *f, const Answer *a)
{
    if (a->status != Navigation_PathStatus_Complete) return 1e30;
    double cost = 0;
    for (int i = 1; i < purr_list_count(a->corners); i++) cost += walk_cost(f, corner(a, i - 1), corner(a, i));
    return cost;
}

// A way round ground that costs 5 a metre runs along its edge, 20 m that cost 20: a link that costs 25 is no better
PURR_TEST(break_a_way_along_the_edge_of_dear_ground)
{
    for (int turn = 0; turn < 4; turn++) {
        begin();
        Plan *plan = floor_at(0, at3(0, 0, 0), -10, -10, 20, 20, 1);
        plan->price = 5;
        const purr_float4 dear[4] = {{-5.01f, -10.01f, 10.02f, 10.02f}, {-5.01f, -0.01f, 10.02f, 10.02f}, {-10.01f, -5.01f, 10.02f, 10.02f}, {-0.01f, -5.01f, 10.02f, 10.02f}};
        *(purr_float4 *)purr_list_add(&plan->dear, sizeof(purr_float4), PURR_WHERE_Setup) = dear[turn];
        const float side = turn % 2 ? 4 : -4;
        const purr_float3 a = turn < 2 ? at3(-8, 0, side) : at3(side, 0, -8), b = turn < 2 ? at3(8, 0, side) : at3(side, 0, 8);
        run(2);
        const Answer *r = asks(a, b);
        printf("    %d without: ", turn), show(r);
        Info *i = link_on(10, a, b);
        i->cost = 0, i->entering = 25;
        run(2);
        r = asks(a, b);
        printf("    %d with: ", turn), show(r);
        PURR_CHECK(purr_list_count(r->corners) > 2);
        purr_world_free(&w);
    }
}

PURR_TEST(break_ways_over_dear_ground)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    purr_debug_log_to(quiet);
    static Dear floors[3];
    static Over links[6];
    enum { NODES = 14, QUERIES = 8 };
    double worst = 1, best_of = 1, sum = 0;
    int many = 0, hist[6] = {0}, said_now = 0, less = 0, dearer = 0, by_links = 0, by_far = 0, by_foot = 0;
    double dearest = 1, by_sum = 0, by_worst = 1;
    const int first = env("FIRST", 0), maps = env("MAPS", 100), more_of = env("MORE", 0);
    static int area_of[6], mask_of[6];
    static bool usable[6];
    static const int ONCE[] = {432, 570, 637, 652, 828}; // (went wrong once: round a hole's corner by the far end of the ground, and not by a link that's near)
    for (int each = 0; each < maps + 5; each++) {
        const int map = each < maps ? first + each : ONCE[each - maps];
        dice_state = 32452843u * (uint32_t)(map + 1);
        const int f_count = 1 + map % 3, count = 1 + (int)dice(0, 6);
        const int walks = !more_of ? -1 : map % 4 == 1 ? 1 : map % 4 == 2 ? 3 : -1; // (1: not over what costs more)
        static purr_float3 from[QUERIES], where[QUERIES];
        static int from_on[QUERIES], where_on[QUERIES];
        static purr_float3 foot[QUERIES][64];
        static int foot_many[QUERIES];
        static double between[12][12], out[QUERIES][12], in[QUERIES][12], straight[QUERIES];
        bool full = false; // (a floor with nowhere to stand)
        for (int round = 0; round < 2 && !full; round++) {
            begin();
            if (round == 0) {
                for (int f = 0; f < f_count; f++) {
                    Dear *d = &floors[f];
                    const int squares = more_of && map % 5 < 2 ? 1 + (int)dice(0, 4) : 3 + (int)dice(0, 10);
                    *d = (Dear){.cell = more_of && map % 5 < 2 ? dice(4, 14) : dice(1, 4), .price = dice(1.5f, 6), .dears = 1 + (int)dice(0, 3), .shuts = (int)dice(0, 3), .at = at3((float)f * 60, dice(-2, 2), dice(-4, 4))};
                    d->side = d->cell * (float)squares;
                    if (env("ZERO", -1) >= 0) d->at = at3((float)(f - env("ZERO", 0)) * 60, 0, 0);
                    for (int k = 0; k < 6; k++) {
                        const int x = (int)dice(0, (float)squares), z = (int)dice(0, (float)squares), wide = 1 + (int)dice(0, (float)squares * 0.6f), deep = 1 + (int)dice(0, (float)squares * (k < 3 ? 0.6f : 0.3f));
                        (k < 3 ? d->dear : d->shut)[k % 3] = (purr_float4){-d->side / 2 + (float)x * d->cell - 0.01f, -d->side / 2 + (float)z * d->cell - 0.01f, (float)(k < 3 ? wide : 1) * d->cell + 0.02f, (float)deep * d->cell + 0.02f};
                    }
                }
            }
            for (int f = 0; f < f_count; f++) {
                Plan *plan = floor_at(f, floors[f].at, -floors[f].side / 2, -floors[f].side / 2, floors[f].side, floors[f].side, floors[f].cell);
                plan->price = floors[f].price;
                for (int k = 0; k < floors[f].dears; k++) *(purr_float4 *)purr_list_add(&plan->dear, sizeof(purr_float4), PURR_WHERE_Setup) = floors[f].dear[k];
                for (int k = 0; k < floors[f].shuts; k++) *(purr_float4 *)purr_list_add(&plan->holes, sizeof(purr_float4), PURR_WHERE_Setup) = floors[f].shut[k];
            }
            if (round == 0) {
                for (int k = 0; k < count * 2 + QUERIES * 2; k++) {
                    const int f = (int)dice(0, (float)f_count);
                    purr_float3 p;
                    int again = 0;
                    for (; again < 200; again++) {
                        const float h = floors[f].side / 2 - 0.1f, x = dice(-h, h), z = dice(-h, h);
                        p = at3(floors[f].at.x + x, floors[f].at.y, floors[f].at.z + z);
                        if (!in_any(floors[f].shut, floors[f].shuts, x, z, 0) && (walks != 1 || !in_any(floors[f].dear, floors[f].dears, x, z, 0))) break;
                    }
                    full = full || (more_of && again == 200);
                    if (k < count * 2) links[k / 2].p[k % 2] = p, links[k / 2].floor[k % 2] = f;
                    else if (k < count * 2 + QUERIES) from[k - count * 2] = p, from_on[k - count * 2] = f;
                    else where[k - count * 2 - QUERIES] = p, where_on[k - count * 2 - QUERIES] = f;
                }
                for (int k = 0; k < count; k++) links[k].both = dice(0, 1) < 0.6f, links[k].cost = dice(0, 1) < 0.3f ? 0 : dice(0, 1) < 0.5f ? 1 : dice(0, 3), links[k].entering = dice(0, 1) < 0.3f ? dice(0, 10) : 0;
                for (int k = 0; k < count && more_of; k++) {
                    area_of[k] = dice(0, 1) < 0.5f ? -1 : dice(0, 1) < 0.5f ? 0 : 1;
                    mask_of[k] = dice(0, 1) < 0.6f ? -1 : 1 + (int)dice(0, 3);
                    usable[k] = (mask_of[k] & walks) != 0;
                    for (int e = 0; e < 2; e++) {
                        const Dear *d = &floors[links[k].floor[e]];
                        if (walks == 1 && in_any(d->dear, d->dears, links[k].p[e].x - d->at.x, links[k].p[e].z - d->at.z, 0)) usable[k] = false;
                        // (nor so near its edge that it's joined beside it, or not, by its reach)
                        full = full || (walks == 1 && !in_any(d->dear, d->dears, links[k].p[e].x - d->at.x, links[k].p[e].z - d->at.z, 0) != !in_any(d->dear, d->dears, links[k].p[e].x - d->at.x, links[k].p[e].z - d->at.z, 0.06f));
                    }
                }
                if (full) {
                    purr_world_free(&w);
                    continue;
                }
                run(2);
                for (int i = 0; i < count * 2; i++)
                    for (int j = 0; j < count * 2; j++) ask(links[i / 2].p[i % 2], links[j / 2].p[j % 2]);
                for (int q = 0; q < QUERIES; q++) {
                    ask(from[q], where[q]);
                    for (int i = 0; i < count * 2; i++) ask(from[q], links[i / 2].p[i % 2]), ask(links[i / 2].p[i % 2], where[q]);
                }
                for (int i = 0; i < purr_list_count(w.Setup.asks); i++) ((Question *)purr_list_at(w.Setup.asks, i, sizeof(Question)))->mask = walks;
                run(1);
                int n = 0;
                for (int i = 0; i < count * 2; i++)
                    for (int j = 0; j < count * 2; j++, n++) between[i][j] = links[i / 2].floor[i % 2] == links[j / 2].floor[j % 2] ? path_cost(&floors[links[i / 2].floor[i % 2]], answer(n)) : 1e30;
                for (int q = 0; q < QUERIES; q++) {
                    foot_many[q] = purr_list_count(answer(n)->corners);
                    for (int i = 0; i < foot_many[q] && i < 64; i++) foot[q][i] = corner(answer(n), i);
                    straight[q] = from_on[q] == where_on[q] ? path_cost(&floors[from_on[q]], answer(n)) : 1e30, n++;
                    for (int i = 0; i < count * 2; i++, n += 2) {
                        out[q][i] = links[i / 2].floor[i % 2] == from_on[q] ? path_cost(&floors[from_on[q]], answer(n)) : 1e30;
                        in[q][i] = links[i / 2].floor[i % 2] == where_on[q] ? path_cost(&floors[where_on[q]], answer(n + 1)) : 1e30;
                    }
                }
                purr_world_free(&w);
                continue;
            }
            for (int k = 0; k < count; k++) {
                Info *i = link_on(100 + k, links[k].p[0], links[k].p[1]);
                i->bothWays = links[k].both, i->cost = links[k].cost, i->entering = links[k].entering, i->reach = 0.05f;
                if (more_of) i->area = area_of[k], i->mask = mask_of[k], i->single = k % 2, i->follows = k % 3 != 0;
            }
            run(2);
            for (int q = 0; q < QUERIES; q++) ask(from[q], where[q])->mask = walks;
            static int casts_at[QUERIES];
            int casts = 0;
            for (int q = 0; q < QUERIES && env("DUMP", 0); q++) {
                // (What the package says each leg of the way on foot costs)
                casts_at[q] = casts;
                for (int i = 1; i < foot_many[q] && i < 64; i++, casts++) {
                    More *m = more(Mores_Cast, from_on[q]);
                    const purr_float3 o = floors[from_on[q]].at;
                    m->from = at3(foot[q][i - 1].x - o.x, foot[q][i - 1].y - o.y, foot[q][i - 1].z - o.z), m->to = at3(foot[q][i].x - o.x, foot[q][i].y - o.y, foot[q][i].z - o.z), m->mask = walks;
                }
            }
            run(1);
            for (int q = 0; q < QUERIES; q++) {
                double cost[12], best = straight[q];
                bool over_links = false;
                bool done[12] = {false};
                int by[12], last_one = -1; // (how it got there, for DUMP)
                for (int i = 0; i < count * 2; i++) cost[i] = out[q][i], by[i] = -1;
                while (true) {
                    int u = -1;
                    for (int i = 0; i < count * 2; i++)
                        if (!done[i] && cost[i] < 1e29 && (u < 0 || cost[i] < cost[u])) u = i;
                    if (u < 0) break;
                    done[u] = true;
                    // (An end only counts as where one gets off: as a point on the way it would beat how ground that costs more is searched today)
                    const int k = u / 2, other = u ^ 1;
                    if ((u & 1) && !links[k].both) continue;
                    if (more_of && !usable[k]) continue;
                    const double metre = more_of && area_of[k] >= 0 ? (area_of[k] ? (double)floors[links[k].floor[u & 1]].price : 1) : (double)links[k].cost;
                    const double off = cost[u] + (double)apart(links[k].p[0], links[k].p[1]) * metre + (double)links[k].entering;
                    if (off + in[q][other] < best) best = off + in[q][other], over_links = true, last_one = u;
                    for (int i = 0; i < count * 2; i++)
                        if (off + between[other][i] < cost[i]) cost[i] = off + between[other][i], by[i] = u;
                }
                const Answer *a = answer(q);
                if ((best > 1e29) != (a->status != Navigation_PathStatus_Complete)) {
                    printf("    map %d %d: %.3f is the least and it says %d\n", map, q, best, a->status), show(a);
                    PURR_CHECK(false);
                    continue;
                }
                if (best > 1e29) continue;
                double got = 0;
                for (int i = 1; i < purr_list_count(a->corners); i++) {
                    const purr_float3 p = corner(a, i - 1), n = corner(a, i);
                    double step = 1e30;
                    for (int f = 0; f < f_count; f++)
                        if (fabsf(p.x - floors[f].at.x) < floors[f].side / 2 + 0.01f && fabsf(n.x - floors[f].at.x) < floors[f].side / 2 + 0.01f) step = walk_cost(&floors[f], p, n);
                    for (int k = 0; k < count; k++)
                        for (int e = 0; e < (links[k].both ? 2 : 1); e++)
                            if (apart(p, links[k].p[e]) < 0.01f && apart(n, links[k].p[e ^ 1]) < 0.01f && (!more_of || usable[k]))
                                step = fmin(step, (double)apart(p, n) * (more_of && area_of[k] >= 0 ? (area_of[k] ? (double)floors[links[k].floor[e]].price : 1) : (double)links[k].cost) + (double)links[k].entering);
                    got += step;
                }
                const double ratio = best > 0.05 ? got / best : 1;
                less += ratio < 0.98;
                if (got > straight[q] * 1.001) dearer++, dearest = fmax(dearest, got / straight[q]);
                if (over_links) by_links++, by_sum += ratio, by_worst = fmax(by_worst, ratio), by_far += ratio > 1.2, by_foot += got > straight[q] * 0.999 && ratio > 1.05;
                best_of = fmin(best_of, ratio);
                worst = fmax(worst, ratio);
                sum += ratio;
                many++;
                hist[ratio < 1.001 ? 0 : ratio < 1.01 ? 1 : ratio < 1.05 ? 2 : ratio < 1.2 ? 3 : ratio < 1.5 ? 4 : 5]++;
                if ((env("DUMP", 0) && ratio > (double)env("DUMP", 0) / 100) || ratio * 100 < env("BELOW", 0)) {
                    printf("    map %d %d: %.3f, put together %.3f, straight %.3f, walks %d", map, q, got, best, straight[q], walks), show(a);
                    for (int u = last_one, n = 0; u >= 0 && n < 12; u = by[u], n++) printf("      onto link %d at end %d for %.3f, area %d mask %d", u / 2, u % 2, cost[u], area_of[u / 2], mask_of[u / 2]);
                    printf(", on for %.3f\n", last_one < 0 ? 0 : in[q][last_one ^ 1]);
                    printf("      on foot:");
                    for (int i = 0; i < foot_many[q] && i < 64; i++) {
                        const Casted *c = i ? (const Casted *)purr_list_at(w.Moring.said, casts_at[q] + i - 1, sizeof(Casted)) : NULL;
                        if (c) printf(" -%.2f, says %.2f%s->", walk_cost(&floors[from_on[q]], foot[q][i - 1], foot[q][i]), (double)c->cost, c->stops ? " and stops" : "");
                        printf(" (%.3f %.3f)", (double)foot[q][i].x, (double)foot[q][i].z);
                    }
                    puts("");
                    for (int f = 0; f < f_count; f++) {
                        printf("      floor %d at (%.2f %.2f %.2f) side %.2f cell %.2f price %.2f\n", f, (double)floors[f].at.x, (double)floors[f].at.y, (double)floors[f].at.z, (double)floors[f].side, (double)floors[f].cell, (double)floors[f].price);
                        for (int k = 0; k < floors[f].dears; k++) printf("        dear from %.2f %.2f, %.2f by %.2f\n", (double)floors[f].dear[k].x, (double)floors[f].dear[k].y, (double)floors[f].dear[k].z, (double)floors[f].dear[k].w);
                        for (int k = 0; k < floors[f].shuts; k++) printf("        shut from %.2f %.2f, %.2f by %.2f\n", (double)floors[f].shut[k].x, (double)floors[f].shut[k].y, (double)floors[f].shut[k].z, (double)floors[f].shut[k].w);
                    }
                    for (int k = 0; k < count; k++) printf("      link (%.2f %.2f %.2f) (%.2f %.2f %.2f) area %d mask %d usable %d both %d cost %.2f entering %.2f\n", (double)links[k].p[0].x, (double)links[k].p[0].y, (double)links[k].p[0].z, (double)links[k].p[1].x, (double)links[k].p[1].y, (double)links[k].p[1].z, area_of[k], mask_of[k], usable[k], links[k].both, (double)links[k].cost, (double)links[k].entering);
                }
                if (ratio > (double)env("OVER", 105) / 100 && said_now++ < env("SAY", 5)) printf("    map %d %d: %.3f where %.3f is the least (%.2f), %d floors %d links, straight %.3f\n", map, q, got, best, ratio, f_count, count, straight[q] > 1e29 ? -1 : straight[q]), show(a);
            }
            purr_world_free(&w);
        }
    }
    printf("    %d ways, %.4f of the least on the whole, %.3f at worst and %.3f at best; within 0.1%% %d, 1%% %d, 5%% %d, 20%% %d, 50%% %d, more %d; %d cost less than the ones put together\n", many, sum / many, worst, best_of, hist[0], hist[1], hist[2], hist[3], hist[4], hist[5], less);
    printf("    %d cost more than with no links at all, %.3f times at worst; of %d that are best over links: %.4f on the whole, %.3f at worst, %d over 1.2, %d go on foot\n", dearer, dearest, by_links, by_sum / by_links, by_worst, by_far, by_foot);
    PURR_CHECK(worst < 1.1 && sum / many < 1.002 && dearer == 0);
    purr_debug_log_to(NULL);
}

// ---------------------------------------------------------------- how long it takes, for ways links may be laid out that nobody thinks of

// `count` paths a tick over one floor of `cell` m squares, 100 m by 100: links all from one place, spread, or a chain
static void time_paths(const char *of, int links, float cell, float cost, int kind)
{
    begin();
    if (kind == 3) {
        // A chain: as many small floors one after another, from each to the next
        for (int f = 0; f <= links; f++) floor_at(f, at3((float)f * 6, 0, 0), 0, 0, 5, 5, 5);
        for (int k = 0; k < links; k++) link_on(1000 + k, at3((float)k * 6 + 4.5f, 0, 2.5f), at3((float)k * 6 + 6.5f, 0, 2.5f))->cost = cost;
    } else {
        Plan *plan = floor_at(0, at3(0, 0, 0), 0, 0, 100, 100, cell);
        if (cell < 2)
            for (int i = 0; i < 10; i++)
                for (int j = 0; j < 10; j++) {
                    if (kind == 5) *(purr_float4 *)purr_list_add(&plan->dear, sizeof(purr_float4), PURR_WHERE_Setup) = (purr_float4){(float)i * 10 + 3, (float)j * 10 + 3, 3, 3};
                    else hole(plan, (float)i * 10 + 3, (float)j * 10 + 3, 3, 3);
                }
        if (kind == 5) plan->price = 4;
        if (kind == 4) floor_at(1, at3(0, 0, 150), 0, 0, 10, 10, 1);
        dice_state = 5;
        for (int k = 0; k < links; k++) {
            const purr_float3 a = kind == 1 ? at3(50 + dice(-0.05f, 0.05f), 0, 50 + dice(-0.05f, 0.05f)) : at3(dice(1, 99), 0, dice(1, 99));
            link_on(1000 + k, a, at3(dice(1, 99), 0, dice(1, 99)))->cost = cost;
        }
    }
    run(2);
    dice_state = 9;
    for (int i = 0; i < 40; i++) {
        if (kind == 3) ask(at3(dice(1, 4), 0, dice(1, 4)), at3((float)links * 6 + dice(1, 4), 0, dice(1, 4)));
        else if (kind == 4) ask(at3(dice(1, 99), 0, dice(1, 99)), at3(dice(1, 9), 0, 150 + dice(1, 9)));
        else ask(at3(dice(1, 40), 0, dice(1, 99)), at3(dice(60, 99), 0, dice(1, 99)));
    }
    w.Setup.keeps = true;
    run(1);
    const uint64_t from = purr_time_now_ns();
    int rounds = 0;
    do run(1), rounds++;
    while (rounds < 5 && ms_since(from) < 1500);
    const double took = ms_since(from) / rounds;
    int whole = 0;
    for (int i = 0; i < 40; i++) whole += answer(i)->status == Navigation_PathStatus_Complete;
    printf("    %-44s %5d links: %9.1f us a path (%d ways, %d whole)\n", of, links, took * 1000 / 40, ways(), whole);
    purr_world_free(&w);
}

PURR_TEST(break_time_of_paths)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    static const int MANY[] = {0, 10, 60, 70, 300, 1000};
    if (!env("TIMES", 0)) return;
    if (env("LINKS", 0)) {
        time_paths("as asked", env("LINKS", 0), (float)env("CELL", 1), (float)env("COST", 100) * 0.01f, env("KIND", 0));
        return;
    }
    for (int k = 0; k < 6; k++) time_paths("spread, cost 1, 18,000 triangles", MANY[k], 1, 1, 0);
    for (int k = 1; k < 6; k++) time_paths("spread, cost 0, 18,000 triangles", MANY[k], 1, 0, 0);
    for (int k = 1; k < 6; k++) time_paths("spread, cost 0.9, 18,000 triangles", MANY[k], 1, 0.9f, 0);
    for (int k = 1; k < 6; k++) time_paths("all from one place, cost 1", MANY[k], 1, 1, 1);
    for (int k = 1; k < 6; k++) time_paths("all from one place, cost 0", MANY[k], 1, 0, 1);
    for (int k = 0; k < 6; k++) time_paths("on two triangles, cost 1", MANY[k], 100, 1, 0);
    for (int k = 1; k < 6; k++) time_paths("on two triangles, cost 0", MANY[k], 100, 0, 0);
    for (int k = 0; k < 6; k++) time_paths("goal on an island none goes to, cost 1", MANY[k], 1, 1, 4);
    for (int k = 0; k < 6; k++) time_paths("ground that costs more in places, cost 1", MANY[k], 1, 1, 5);
    for (int k = 1; k < 6; k++) time_paths("ground that costs more in places, cost 0", MANY[k], 1, 0, 5);
    time_paths("a chain", 10, 1, 1, 3), time_paths("a chain", 60, 1, 1, 3), time_paths("a chain", 70, 1, 1, 3), time_paths("a chain", 200, 1, 1, 3), time_paths("a chain, free", 200, 1, 0, 3);
}

static double worst_of(int n)
{
    double worst = 0;
    for (int i = 0; i < n; i++) {
        const uint64_t from = purr_time_now_ns();
        run(1);
        worst = fmax(worst, ms_since(from));
    }
    return worst;
}

// 1,000 agents: what a tick takes as something comes about, and the ones after it
PURR_TEST(break_time_of_a_crowd)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (!env("TIMES", 0)) return;
    for (int k = 0; k < 8; k++) {
        crowd(1000, k == 0 ? 0 : k == 7 ? 1 : 40, k == 7);
        run(50);
        const double rest = ticks(20);
        const char *what[] = {"no links, a box comes", "one of 40 closes", "all of 40 close", "all of 40 open again", "one closes or opens every tick", "one moves a little every tick", "ground with 40 links turns", "one single link for all"};
        double took = 0, after = 0;
        if (k == 0) to(Acts_Place, 30, at3(50, 0, 20)), took = worst_of(3), after = ticks(20);
        if (k == 1) act(Acts_Close, 2020), took = worst_of(3), after = ticks(20);
        if (k == 2 || k == 3) {
            for (int i = 0; i < 40; i++) act(Acts_Close, 2000 + i);
            took = worst_of(3), after = ticks(20);
        }
        if (k == 3) {
            for (int i = 0; i < 40; i++) act(Acts_Open, 2000 + i);
            took = worst_of(3), after = ticks(20);
        }
        if (k == 4)
            for (int i = 0; i < 20; i++) {
                act(i % 2 ? Acts_Open : Acts_Close, 2020);
                const double t = worst_of(1);
                took = fmax(took, t), after += t / 20;
            }
        if (k == 5)
            for (int i = 0; i < 20; i++) {
                act(Acts_Link, 2020)->link = (Info){.start = at3(50 + (float)i * 0.01f, 0, 47.5f), .end = at3(50, 3, 52.5f), .bothWays = true, .cost = 1, .enabled = true, .mask = -1};
                const double t = worst_of(1);
                took = fmax(took, t), after += t / 20;
            }
        if (k == 6) to(Acts_Turn, 1, at3(0, 0.02f, 0)), took = worst_of(20), after = ticks(20);
        if (k == 7) took = worst_of(20), after = ticks(100);
        printf("    %-32s %7.3f ms at rest, %8.3f the worst tick, %7.3f a tick on the whole after (%d went over)\n", what[k], rest, took, after, w.Log.crossed);
        purr_world_free(&w);
    }
}

// Wide links and lists of them, at rest and as their ground moves
PURR_TEST(break_time_of_many_wide_links)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (!env("TIMES", 0)) return;
    for (int k = 0; k < 4; k++) {
        const int links = k == 0 ? 1 : k == 1 ? 100 : 400;
        const float width = k == 0 ? 90 : 10;
        begin();
        floor_at(0, at3(0, 0, 0), 0, 0, 100, 48, 1);
        floor_at(1, at3(0, 3, 0), 0, 52, 100, 48, 1);
        for (int i = 0; i < links; i++) link_on(2000 + i, at3(k == 0 ? 50 : 6 + (float)(i % 88), 0, 47.5f - (float)(i / 88) * 2), at3(k == 0 ? 50 : 6 + (float)(i % 88), 3, 52.5f + (float)(i / 88) * 2))->width = width;
        uint64_t from = purr_time_now_ns();
        run(2);
        const double first = ms_since(from);
        const double rest = ticks(20);
        dice_state = 3;
        for (int i = 0; i < 40; i++) ask(at3(dice(1, 99), 0, dice(1, 40)), at3(dice(1, 99), 3, dice(60, 99)));
        w.Setup.keeps = true;
        run(1);
        const double paths = ticks(5);
        w.Setup.keeps = false;
        run(2);
        for (int i = 0; i < 20; i++) unit(Acts_Agent, 3000 + i, at3(dice(1, 99), 0, dice(1, 40)), at3(dice(1, 99), 3, dice(60, 99)));
        run(20);
        const double agents = ticks(20);
        to(Acts_Turn, 1, at3(0, 0.01f, 0));
        const double turns = worst_of(20);
        printf("    %3d links %2.0f m wide (%d ways): %.2f ms to join, %.3f a tick at rest, %.1f us a path, %.3f a tick with 20 agents, %.3f as the ground turns\n", links, (double)width, ways(), first, rest, (paths - rest) * 1000 / 40, agents, turns);
        purr_world_free(&w);
        if (k == 2) break;
    }
}

// One lift with one link beside a big floor, and other things that come about every tick
PURR_TEST(break_time_of_a_lift)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (!env("TIMES", 0)) return;
    for (int k = 0; k < 6; k++) {
        begin();
        floor_at(0, at3(0, 0, 0), 0, 0, 100, 100, 1);
        floor_at(1, at3(0, 3, 0), 0, 103, 5, 5, 5);
        if (k) link_on(2000, at3(2, 0, 99.5f), at3(2, 3, 103.5f));
        if (k == 5) for (int i = 1; i < 100; i++) link_on(2000 + i, at3(2 + (float)(i % 90), 0, 90), at3(2 + (float)(i % 90), 0, 95));
        run(3);
        const double rest = ticks(20);
        double worst = 0, sum = 0;
        for (int i = 0; i < 30; i++) {
            if (k < 2 || k == 5) to(Acts_Turn, 1, at3(0, 0.02f, 0));
            if (k == 2) act(Acts_Link, 2000)->link = (Info){.start = at3(2 + (float)i * 0.02f, 0, 99.5f), .end = at3(2, 3, 103.5f), .bothWays = true, .cost = 1, .enabled = true, .mask = -1};
            if (k == 3) act(i % 2 ? Acts_Open : Acts_Close, 2000);
            if (k == 4) to(Acts_Turn, 0, at3(0, 0.001f, 0));
            const double t = worst_of(1);
            worst = fmax(worst, t), sum += t;
        }
        static const char *const SAID[] = {"the lift turns, no link", "the lift turns, one link", "the link moves", "the link closes and opens", "the big floor turns, one link", "the lift turns, 99 more links"};
        printf("    %-32s %.4f ms at rest, %.4f a tick as it does and %.4f at worst\n", SAID[k], rest, sum / 30, worst);
        purr_world_free(&w);
    }
}

// ---------------------------------------------------------------- the rest of what a game may do

static void floors_apart(void)
{
    begin();
    floor_at(0, at3(0, 0, 0), -5, -5, 10, 10, 1);
    floor_at(1, at3(13, 4, 0), -5, -5, 10, 10, 1);
}

// Its link is behind it wherever its object was put meanwhile, moved by the agent or not
PURR_TEST(break_complete_from_far_away)
{
    for (int still = 0; still < 2; still++)
        for (int far = 0; far < 3; far++) {
            floors_apart();
            link_on(10, at3(4.5f, 0, 0), at3(8.5f, 4, 0));
            Walks *u = unit(Acts_Agent, 50, at3(2, 0, 0), at3(16, 4, 0));
            u->own = true, u->still = still;
            for (int t = 0; t < 200 && !seen(50)->on; t++) run(1);
            PURR_CHECK(seen(50)->on);
            if (far == 1) to(Acts_Place, 50, at3(500, 300, -200));
            if (far == 2) to(Acts_Place, 50, at3(13, 4, -4)); // (On the other floor already)
            run(3);
            act(Acts_Complete, 50);
            run(1);
            // (Where it doesn't move its object, it's by itself where it walks)
            const purr_float3 after = still ? seen(50)->place : seen(50)->at;
            PURR_CHECK(!seen(50)->on && apart(after, at3(8.5f, 4, 0)) < 0.3f);
            run(300);
            PURR_CHECK(apart(seen(50)->place, at3(16, 4, 0)) < 0.2f);
            if (apart(after, at3(8.5f, 4, 0)) >= 0.3f || apart(seen(50)->place, at3(16, 4, 0)) >= 0.2f) printf("    still %d far %d: (%.2f %.2f %.2f) after\n", still, far, (double)after.x, (double)after.y, (double)after.z), show_unit(50);
            purr_world_free(&w);
        }
}

// A hole is cut where one's to get on, or where it's to come down, while it's before, on or behind the link, and is gone again
PURR_TEST(break_a_hole_at_either_end)
{
    for (int kind = 0; kind < 3; kind++)
        for (int end = 0; end < 2; end++)
            for (int when = 0; when < 4; when++) {
                floors_apart();
                link_on(10, at3(4.5f, 0, 0), at3(8.5f, 4, 0));
                unit(kind == 0 ? Acts_Agent : kind == 1 ? Acts_Follower : Acts_Strider, 50, at3(1, 0, 0), at3(16, 4, 0));
                to(Acts_Place, 30, at3(-100, 0, 0));
                run(3);
                to(Acts_Box, 30, at3(3, 2, 3));
                run(3);
                for (int t = 0; t < 400 && when > 0 && !seen(50)->on; t++) run(1);
                if (when == 2) run(30);
                if (when == 3) for (int t = 0; t < 400 && seen(50)->on; t++) run(1);
                to(Acts_Place, 30, end ? at3(8.5f, 4, 0) : at3(4.5f, 0, 0));
                purr_float3 was = seen(50)->at;
                float most = 0;
                for (int t = 0; t < 700; t++) {
                    if (t == 200) to(Acts_Place, 30, at3(-100, 0, 0));
                    run(1);
                    const float far = apart(seen(50)->at, was);
                    was = seen(50)->at;
                    if (far > most) most = far;
                }
                const float off = apart(was, at3(16, 4, 0));
                if (off > 0.6f || most > 0.5f) {
                    printf("    kind %d end %d when %d: %.2f off, %.2f at most in a tick ", kind, end, when, (double)off, (double)most), show_unit(50);
                    PURR_CHECK(off <= 0.6f);
                }
                purr_world_free(&w);
            }
}

// A link on an object that's mirrored, sized, turned, leaning, or one whose up is z, is where the object has it
PURR_TEST(break_where_the_object_has_it)
{
    for (int k = 0; k < 6; k++) {
        floors_apart();
        link_on(10, at3(0, 0, 0), at3(1, 0, 0));
        run(2);
        to(Acts_Place, 10, at3(6.5f, 2, 0));
        const purr_float3 scale[] = {{1, 1, 1}, {-1, 1, 1}, {2, 0.5f, 1}, {-0.5f, -2, 3}, {1, 1, 1}, {1, 1, 1}};
        Info info = {.start = at3(-2, -2, 1), .end = at3(2, 2, 1), .bothWays = true, .cost = 1, .enabled = true, .mask = -1, .reach = 0.2f, .sized = true};
        if (k == 1) info.start.x = 2, info.end.x = -2;
        if (k == 2) info.start = at3(-1, -4, 1), info.end = at3(1, 4, 1);
        if (k == 3) info.start = at3(4, 1, 1.0f / 3), info.end = at3(-4, -1, 1.0f / 3);
        if (k == 4) to(Acts_Place, 10, at3(650, 0, 200)); // (Unreal's, in centimetres with z up)
        if (k == 5) info.start = at3(-2, 1, 2), info.end = at3(2, 1, -2); // leaning by a quarter about x: (x, y, z) is at (x, -z, y)
        if (k == 4) {
            More *m = more(Mores_PlaceUp, 10);
            m->link = info;
        } else act(Acts_Link, 10)->link = info;
        if (k != 4) more(Mores_Scale, 10)->to = scale[k];
        if (k == 5) more(Mores_Lean, 10)->to = at3(1.57079633f, 0, 0);
        run(3);
        ask(at3(0, 0, 0), at3(16, 4, 0));
        run(1);
        const Answer *a = answer(0);
        printf("    %d: ", k), show(a);
        PURR_CHECK(a->status == Navigation_PathStatus_Complete && past(a, at3(4.5f, 0, 1)));
        purr_world_free(&w);
    }
}

// What's said to a link that isn't there, or is only just
PURR_TEST(break_closing_what_is_not_there)
{
    floors_apart();
    run(2);
    said = 0;
    purr_debug_log_to(quiet);
    act(Acts_Close, 0);
    run(1);
    printf("    closing the link of an object with none: %d errors\n", said);
    PURR_CHECK(said > 0);
    said = 0;
    link_on(10, at3(4.5f, 0, 0), at3(8.5f, 4, 0));
    act(Acts_Close, 10);
    run(3);
    const Answer *a = asks(at3(0, 0, 0), at3(16, 4, 0));
    printf("    placed and closed in one tick: %d errors, a way over it: %d\n", said, a->status == Navigation_PathStatus_Complete);
    PURR_CHECK(said > 0 || a->status != Navigation_PathStatus_Complete);
    purr_debug_log_to(NULL);
    purr_world_free(&w);
}

// As break_lists_in_one_tick, for one link: taken away and placed again with SetLink
PURR_TEST(break_removed_and_set_in_one_tick)
{
    floors_apart();
    link_on(10, at3(4.5f, 0, 0), at3(8.5f, 4, 0));
    run(2);
    const int before = ways();
    act(Acts_Unlink, 10);
    link_on(10, at3(4.5f, 0, 2), at3(8.5f, 4, 2));
    run(3);
    printf("    %d ways before and %d after\n", before, ways());
    PURR_CHECK(ways() == before);
    purr_world_free(&w);
}

// ---------------------------------------------------------------- a straight walk's cost

// Along the edge of open ground a walk costs what's beside it, once, and it isn't stopped. What a way on foot costs is told by such walks, so
// one that says too much has a dearer way over a link taken instead
PURR_TEST(break_a_walk_along_the_edge)
{
    int many = 0, wrong = 0, stops = 0;
    double worst = 1;
    dice_state = 1084;
    for (int k = 0; k < env("MAPS", 200); k++) {
        // Two squares side by side, and one of them costs more. Along the edge they have in common, there and back
        const float c = dice(0.7f, 5), x = dice(-40, 40), z = dice(-40, 40), price = dice(1.5f, 6);
        begin();
        Plan *plan = floor_at(0, at3(0, 0, 0), x, z, c * 2, c, c);
        plan->price = price;
        *(purr_float4 *)purr_list_add(&plan->dear, sizeof(purr_float4), PURR_WHERE_Setup) = (purr_float4){x + c - 0.01f, z - 0.01f, c + 0.02f, c + 0.02f};
        run(2);
        for (int back = 0; back < 2; back++) {
            More *m = more(Mores_Cast, 0);
            m->from = at3(x + c, 0, back ? z + c : z), m->to = at3(x + c, 0, back ? z : z + c), m->mask = -1;
        }
        run(1);
        for (int back = 0; back < 2; back++) {
            const Casted *said = (const Casted *)purr_list_at(w.Moring.said, back, sizeof(Casted));
            const bool dear = said->cost > c * 1.01f;
            many++, wrong += dear, stops += said->stops;
            worst = fmax(worst, (double)(said->cost / c));
            if (dear && wrong < env("SAY", 3)) printf("    two squares of %.3f m, one costs %.2f: from (%.3f %.3f) to (%.3f %.3f) costs %.3f, and it says %.3f%s\n", (double)c, (double)price, (double)(x + c), (double)(back ? z + c : z), (double)(x + c), (double)(back ? z : z + c), (double)c, (double)said->cost, said->stops ? " and stops" : "");
        }
        purr_world_free(&w);
    }
    printf("    %d walks, %d cost too much, %.2f times at worst, and %d stop\n", many, wrong, worst, stops);
    PURR_CHECK(wrong == 0);
}

// ---------------------------------------------------------------- one that looks for its way anew all the time, as with a goal that's never still

// What one step of a way costs, over the flat or leaning floors of break_ways_over_large_ground
static double step_cost(const Wide *floors, int f_count, const Over *links, int count, purr_float3 p, purr_float3 n, bool *over)
{
    double step = 1e30;
    *over = false;
    for (int f = 0; f < f_count; f++) {
        const float half = floors[f].side / 2 + 0.01f;
        if (fabsf(p.y - floors[f].at.y) < 0.01f && fabsf(n.y - floors[f].at.y) < 0.01f && fabsf(p.x - floors[f].at.x) < half && fabsf(n.x - floors[f].at.x) < half && fabsf(p.z - floors[f].at.z) < half && fabsf(n.z - floors[f].at.z) < half) step = (double)apart(p, n);
    }
    for (int k = 0; k < count; k++)
        for (int e = 0; e < (links[k].both ? 2 : 1); e++) {
            float o1, o2;
            const float b1 = along_edge(p, links[k].p[e], links[k].aside, &o1), b2 = along_edge(n, links[k].p[e ^ 1], links[k].aside, &o2);
            if (o1 > 0.01f || o2 > 0.01f || fabsf(b1 - b2) * links[k].width > 0.05f) continue;
            const double c = (double)apart(p, n) * (double)links[k].cost + (double)links[k].entering;
            if (c < step + 0.001 + step * 1e-4) step = fmin(step, c), *over = true; // (one that costs as much as walking is a link all the same)
        }
    return step;
}

PURR_TEST(games_look_for_the_way_all_the_time)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    purr_debug_log_to(quiet);
    static Wide floors[5];
    static Over links[40];
    enum { WALKERS = 16, ROUNDS = 600 };
    const int first = env("FIRST", 0), maps = env("MAPS", 40);
    int all = 0, never = 0, grew = 0, looks = 0, longer = 0;
    double most = 1, most_walked = 1;
    for (int map = first; map < first + maps; map++) {
        dice_state = 86028121u * (uint32_t)(map + 1);
        const int f_count = 1 + map % 4, count = 2 + (int)dice(0, 30);
        begin();
        for (int f = 0; f < f_count; f++) {
            floors[f] = (Wide){.side = dice(8, 60)};
            floors[f].cell = floors[f].side / (float)(1 + (int)dice(0, map % 2 ? 3 : 20));
            floors[f].at = at3((float)f * 70, dice(-2, 2), dice(-5, 5));
            floor_at(f, floors[f].at, -floors[f].side / 2, -floors[f].side / 2, floors[f].side, floors[f].side, floors[f].cell);
        }
        run(2);
        const float free_ones = dice(0, 1) < 0.5f ? 0 : dice(0, 0.6f);
        for (int k = 0; k < count; k++) {
            Over *l = &links[k];
            *l = (Over){.both = dice(0, 1) < 0.6f};
            const float kind = dice(0, 1);
            l->cost = kind < free_ones ? (dice(0, 1) < 0.5f ? 0 : dice(0, 1)) : dice(0, 1) < 0.5f ? 1 : dice(1, 3);
            l->entering = dice(0, 1) < 0.2f ? dice(0, 20) : 0;
            for (int e = 0; e < 2; e++) {
                const int f = l->floor[e] = (int)dice(0, (float)f_count);
                const float half = floors[f].side / 2 - 0.05f;
                l->x[e] = dice(-half, half), l->z[e] = dice(-half, half);
                l->p[e] = on_wide(&floors[f], l->x[e], l->z[e]);
            }
            Info *i = link_on(100 + k, l->p[0], l->p[1]);
            i->bothWays = l->both, i->cost = l->cost, i->entering = l->entering, i->reach = 0.05f;
            if (dice(0, 1) < 0.8f) {
                const purr_float3 d = at3(l->p[1].x - l->p[0].x, 0, l->p[1].z - l->p[0].z);
                const float far = hypotf(d.x, d.z);
                float half = dice(0.2f, 20);
                const purr_float3 across = at3(d.z / far, 0, -d.x / far);
                for (int e = 0; e < 2; e++) {
                    const float edge = floors[l->floor[e]].side / 2 - 0.02f;
                    for (int side = -1; side <= 1; side += 2)
                        while (half > 0.05f && (fabsf(l->x[e] + across.x * half * (float)side) > edge || fabsf(l->z[e] + across.z * half * (float)side) > edge)) half *= 0.9f;
                }
                if (half > 0.05f) l->width = half * 2, l->aside = at3(across.x * half, 0, across.z * half), i->width = l->width;
            }
        }
        run(2);
        static purr_float3 at[WALKERS], goal[WALKERS];
        static double was[WALKERS], spent[WALKERS], begun[WALKERS];
        static float stride[WALKERS];
        static bool done[WALKERS];
        for (int q = 0; q < WALKERS; q++) {
            const int f = (int)dice(0, (float)f_count), g = (int)dice(0, (float)f_count);
            const float h = floors[f].side / 2 - 0.05f, h2 = floors[g].side / 2 - 0.05f;
            at[q] = on_wide(&floors[f], dice(-h, h), dice(-h, h)), goal[q] = on_wide(&floors[g], dice(-h2, h2), dice(-h2, h2));
            was[q] = -1, spent[q] = 0, done[q] = false, stride[q] = dice(0, 1) < 0.5f ? dice(0.05f, 0.4f) : dice(0.4f, 4);
        }
        for (int round = 0; round < ROUNDS; round++) {
            int left = 0;
            for (int q = 0; q < WALKERS; q++) ask(at[q], goal[q]), left += !done[q];
            if (!left) break;
            run(1);
            for (int q = 0; q < WALKERS; q++) {
                if (done[q]) continue;
                const Answer *a = answer(q);
                const int many = purr_list_count(a->corners);
                if (a->status != Navigation_PathStatus_Complete || many < 2) {
                    done[q] = true;
                    if (round && apart(at[q], goal[q]) > 0.05f) printf("    map %d %d: no way any more after %d\n", map, q, round), never++;
                    continue;
                }
                double cost = 0;
                bool over;
                for (int i = 1; i < many; i++) cost += step_cost(floors, f_count, links, count, corner(a, i - 1), corner(a, i), &over);
                looks++;
                if (env("SHOW", -1) == q && round >= env("FROM", 0) && round < env("FROM", 0) + 8) printf("    %d: %.4f left (%.4f), %.4f walked", round, cost, was[q], spent[q]), show(a);
                if (round == 0) begun[q] = cost, all++;
                else if (cost > was[q] + 0.01 + was[q] * 0.001) {
                    grew++;
                    if (cost / was[q] > most) most = cost / was[q];
                    if (cost / was[q] > (double)env("OVER", 130) / 100 && cost > was[q] + 0.5) printf("    map %d %d, look %d: %.3f is left where %.3f was before the last stride\n", map, q, round, cost, was[q]);
                }
                // On by a stride, or over a link that begins there
                float go = stride[q];
                double paid = 0;
                purr_float3 here = corner(a, 0);
                for (int i = 1; i < many && go > 0; i++) {
                    const purr_float3 n = corner(a, i);
                    const double step = step_cost(floors, f_count, links, count, corner(a, i - 1), n, &over);
                    if (over) {
                        here = n, paid += step;
                        break; // (It looks again as it lands)
                    }
                    const float far = apart(here, n);
                    if (far <= go) here = n, go -= far, paid += (double)far;
                    else here = at3(here.x + (n.x - here.x) * go / far, here.y + (n.y - here.y) * go / far, here.z + (n.z - here.z) * go / far), paid += (double)go, go = 0;
                }
                at[q] = here;
                spent[q] += paid;
                was[q] = cost - paid;
                if (apart(here, goal[q]) < 0.02f) {
                    done[q] = true;
                    if (begun[q] > 0.5 && spent[q] > begun[q] * 1.02) longer++;
                    if (begun[q] > 0.5) most_walked = fmax(most_walked, spent[q] / begun[q]);
                }
            }
        }
        for (int q = 0; q < WALKERS; q++)
            if (env("SHOW", -1) == q)
                for (int k = 0; k < count; k++) printf("      link %d (%.4f %.4f %.4f) (%.4f %.4f %.4f) aside %.4f %.4f both %d cost %.4f entering %.4f\n", k, (double)links[k].p[0].x, (double)links[k].p[0].y, (double)links[k].p[0].z, (double)links[k].p[1].x, (double)links[k].p[1].y, (double)links[k].p[1].z, (double)links[k].aside.x, (double)links[k].aside.z, links[k].both, (double)links[k].cost, (double)links[k].entering);
        for (int q = 0; q < WALKERS; q++)
            if (!done[q] && begun[q] / (double)stride[q] < ROUNDS / 2) printf("    map %d %d: never there, %.2f walked where the first way was %.2f, strides of %.2f\n", map, q, spent[q], begun[q], (double)stride[q]), never++;
        purr_world_free(&w);
    }
    printf("    %d walkers, %d looks: in %d more was left than before, %.3f times at most; %d walked more than their first way, %.3f times at most, and %d never got there\n", all, looks, grew, most, longer, most_walked, never);
    PURR_CHECK(never == 0);
    purr_debug_log_to(NULL);
}

// Who stands right where a wide link that costs nothing begins or ends doesn't go over it and back first: one that's sent on again where it
// lands would do so for ever
PURR_TEST(break_there_and_back_again)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    purr_debug_log_to(quiet);
    const int first = env("FIRST", 0), maps = env("MAPS", 300), agents = env("AGENTS", 0), every = env("EVERY", 1);
    int many = 0, back = 0, long_ones = 0, sent = 0, lost = 0;
    for (int map = first; map < first + maps; map++) {
        dice_state = 15487469u * (uint32_t)(map + 1);
        const int count = env("LINKS", 1 + map % 3);
        const float cell = map % 4 == 0 ? 20 : map % 4 == 1 ? 10 : map % 4 == 2 ? 5 : 1;
        begin();
        for (int f = 0; f < 2; f++) floor_at(f, at3((float)f * 25, 0, 0), -10, -10, 20, 20, cell);
        purr_float3 p[8][2];
        float half[8];
        for (int k = 0; k < count; k++) {
            half[k] = env("WIDE", 100) > (int)dice(0, 100) ? (float)(int)dice(1, 5) : 0;
            for (int e = 0; e < 2; e++) p[k][e] = at3(e ? 17 : 8, 0, (float)(int)dice(-5, 6));
            if (env("ANY", 1)) for (int e = 0; e < 2; e++) p[k][e].x = (float)(int)dice(-9, 10) + 25 * (float)e;
            const purr_float3 d = at3(p[k][1].x - p[k][0].x, 0, p[k][1].z - p[k][0].z);
            Info *i = link_on(100 + k, p[k][0], p[k][1]);
            i->cost = env("COST", 0) / 100.0f, i->reach = 0.05f, i->width = half[k] * 2;
            const float far = hypotf(d.x, d.z);
            for (int e = 0; e < 2; e++) {
                const float by = (float)((int)dice(0, 3) - 1) * half[k]; // (one of its corners, or its middle)
                p[k][e] = at3(p[k][e].x + d.z / far * by, 0, p[k][e].z - d.x / far * by);
            }
        }
        run(2);
        purr_float3 goal[16], start[16];
        for (int q = 0; q < 16; q++) {
            start[q] = p[q % count][q / 3 % 2], goal[q] = at3((float)(int)dice(-9, 10) + 25.0f * (float)(int)dice(0, 2), 0, (float)(int)dice(-9, 10));
            ask(start[q], goal[q]);
        }
        run(1);
        for (int q = 0; q < 16; q++) {
            const Answer *a = answer(q);
            const int n = purr_list_count(a->corners);
            many++;
            bool twice = false;
            for (int i = 0; i < n; i++) {
                for (int j = i + 2; j < n; j++) twice = twice || apart(corner(a, i), corner(a, j)) < 0.05f;
                twice = twice || (i && apart(corner(a, i), start[q]) < 0.05f && apart(corner(a, 0), start[q]) > 0.05f);
            }
            if (!twice) continue;
            if (back++ < env("SAY", 6)) {
                printf("    map %d %d, squares of %g, links", map, q, (double)cell);
                for (int k = 0; k < count; k++) printf(" (%g %g)-(%g %g) half %g", (double)p[k][0].x, (double)p[k][0].z, (double)p[k][1].x, (double)p[k][1].z, (double)half[k]);
                printf(", from (%g %g) to (%g %g):", (double)start[q].x, (double)start[q].z, (double)goal[q].x, (double)goal[q].z), show(a);
            }
        }
        // The same for one that's sent on anew all the time
        for (int q = 0; q < 16 && q < agents; q++) {
            Walks *u = unit(Acts_Agent, 50 + q, env("ONLY", q) == q ? start[q] : at3(-9, 0, 9.5f), env("ONLY", q) == q ? goal[q] : at3(-9, 0, 9.5f));
            u->speed = env("SPEED", 100) / 10.0f;
        }
        int gone[16] = {0};
        bool was[16] = {false};
        for (int t = 0; agents && t < env("TICKS", 900); t++) {
            if (t % every == 0) for (int q = 0; q < 16 && q < agents; q++) if (env("ONLY", q) == q) send(50 + q, at3(goal[q].x + env("JIGGLE", 0) / 1000.0f * (float)(t % 7), 0, goal[q].z));
            run(1);
            if (env("SEE", -1) >= 0 && t % env("STEP", 30) == 0) printf("    %d ", t), show_unit(50 + env("SEE", 0));
            for (int q = 0; q < 16 && q < agents; q++) {
                gone[q] += seen(50 + q)->on && !was[q];
                was[q] = seen(50 + q)->on;
            }
        }
        for (int q = 0; q < 16 && q < agents; q++) {
            sent++;
            const float off = apart(seen(50 + q)->at, goal[q]);
            long_ones += gone[q] > 2, lost += off > 0.5f;
            if ((gone[q] > 2 || off > 0.5f) && long_ones + lost < env("SAY", 6)) {
                printf("    map %d agent %d from (%g %g) to (%g %g): over links %d times, %.2f off:", map, q, (double)start[q].x, (double)start[q].z, (double)goal[q].x, (double)goal[q].z, gone[q], (double)off), show(answer(q));
            }
        }
        purr_world_free(&w);
    }
    printf("    %d of %d ways come by one place twice; of %d agents %d went over more than two links and %d aren't there\n", back, many, sent, long_ones, lost);
    PURR_CHECK(back == 0 && long_ones == 0);
    purr_debug_log_to(NULL);
}

// Whoever is fast gets on a link with somebody standing beside where it begins, and doesn't go round it for ever
PURR_TEST(break_fast_ones_get_on)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    for (int s = 0; s < 5; s++) {
        const float speed = (const float[]){3.5f, 6, 8, 10, 14}[s];
        int bad[3] = {0}, all[3] = {0};
        for (int k = 0; k < env("MANY", 48); k++) {
            const int with = k % 3; // nobody, one 1 to 2 m away, two
            dice_state = 15487469u * (uint32_t)(k / 3 + 1);
            begin();
            for (int f = 0; f < 2; f++) floor_at(f, at3((float)f * 25, 0, 0), -10, -10, 20, 20, 5);
            Info *i = link_on(100, at3(0, 0, 0), at3(20, 0, 0));
            i->cost = 1;
            const float a = dice(0, 6.28f), b = dice(0, 6.28f), c = dice(0, 6.28f), away = dice(1, 2), start = dice(2, 8);
            if (with > 0) unit(Acts_Agent, 60, at3(away * cosf(a), 0, away * sinf(a)), at3(away * cosf(a), 0, away * sinf(a)));
            if (with > 1) unit(Acts_Agent, 61, at3(away * cosf(b), 0, away * sinf(b)), at3(away * cosf(b), 0, away * sinf(b)));
            Walks *u = unit(Acts_Agent, 50, at3(start * cosf(c), 0, start * sinf(c)), at3(28, 0, 5));
            u->speed = speed;
            bool on = false;
            for (int t = 0; t < 1500 && !on; t++) run(1), on = seen(50)->on;
            all[with]++;
            if (!on) {
                if (bad[with]++ < 1) printf("    speed %g, %d stand by: k %d, standing at (%.2f %.2f), from (%.2f %.2f)\n", (double)speed, with, k, (double)(away * cosf(a)), (double)(away * sinf(a)), (double)(start * cosf(c)), (double)(start * sinf(c)));
            }
            purr_world_free(&w);
        }
        printf("    speed %g: not on it after 1500 ticks: %d of %d with nobody by, %d of %d with one, %d of %d with two\n", (double)speed, bad[0], all[0], bad[1], all[1], bad[2], all[2]);
        PURR_CHECK(bad[0] + bad[1] + bad[2] == 0);
    }
}

// One that stands at the end of a way that went only so far, and what's done to it before a link opens
PURR_TEST(break_ones_who_missed)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    static const char *const WHAT[] = {"nothing", "its path is reset", "it's warped", "it's stopped", "it's off", "it's put elsewhere", "its goal is off the ground and links come and go"};
    static const Acts KINDS[] = {Acts_Agent, Acts_Follower, Acts_Strider};
    for (int what = 0; what < 7; what++)
        for (int k = 0; k < 3; k++) {
            if (k && what != 0 && what != 5 && what != 6) continue; // (only agents are told those)
            floors_apart();
            const purr_float3 goal = what == 6 ? at3(4, 0, 9) : at3(14, 4, 0);
            unit(KINDS[k], 50, at3(0, 0, 0), goal);
            int there = 0;
            for (; there < 600; there++) {
                run(1);
                if (there > 5 && !seen(50)->any) break;
            }
            run(5);
            if (what == 1) act(Acts_Reset, 50);
            if (what == 2) to(Acts_Warp, 50, at3(-3, 0, -3));
            if (what == 3) act(Acts_Stop, 50);
            if (what == 4) act(Acts_Disable, 50);
            if (what == 5) to(Acts_Place, 50, at3(-3, 0, 3));
            run(5);
            const purr_float3 was = seen(50)->at;
            const int searched = seen(50)->searched;
            float most = 0;
            int flips = 0;
            bool any = seen(50)->any;
            if (what < 6) link_on(10, at3(4.5f, 0, 0), at3(8.5f, 4, 0));
            for (int t = 0; t < 600; t++) {
                if (what == 6 && t % 2 == 0) link_on(10, at3(4.5f, 0, 0), at3(8.5f, 4, 0));
                if (what == 6 && t % 2 == 1) act(Acts_Unlink, 10);
                run(1);
                most = fmaxf(most, apart(seen(50)->at, was));
                flips += seen(50)->any != any, any = seen(50)->any;
            }
            printf("    %s, kind %d: stood at (%.2f %.2f %.2f) after %d ticks, then went %.3f at most, is %.2f off its goal, any flipped %d times, %d searches\n", WHAT[what], k, (double)was.x, (double)was.y, (double)was.z, there, (double)most, (double)apart(seen(50)->at, goal), flips, seen(50)->searched - searched);
            if (what == 0 || what == 5) PURR_CHECK(apart(seen(50)->at, goal) < 0.6f);
            else PURR_CHECK(most < 0.05f);
            if (what == 3) {
                act(Acts_Resume, 50);
                run(400);
                printf("      resumed: %.2f off\n", (double)apart(seen(50)->at, goal));
                PURR_CHECK(apart(seen(50)->at, goal) < 0.6f);
            }
            purr_world_free(&w);
        }
    if (!env("TIMES", 0)) return;
    for (int still = 0; still < 2; still++) {
        begin();
        floor_at(0, at3(0, 0, 0), 0, 0, 100, 48, 1);
        floor_at(1, at3(0, 3, 0), 0, 52, 100, 48, 1);
        dice_state = 7;
        for (int i = 0; i < env("MANY", 300); i++) {
            const purr_float3 p = at3(1 + (float)(i % 50) * 2, 0, (still ? 37 : 1) + (float)(i / 50) * 2);
            unit(Acts_Agent, 3000 + i, p, still ? at3(p.x, 3 + (float)(i % 2) * 0.0f, p.z + 52 - 36) : p);
        }
        run(600);
        const double rest = ticks(30);
        double most = 0, all = 0;
        for (int t = 0; t < 60; t++) {
            if (t % 2 == 0) link_on(10, at3(-300, 0, 0), at3(-300, 4, 0)), link_on(11, at3(3, 0, 1), at3(5, 0, 1));
            else act(Acts_Unlink, 11);
            const double one = ticks(1);
            all += one, most = fmax(most, one);
        }
        printf("    agents who %s: %.2f ms a tick at rest, %.2f with a link that comes and goes, %.2f at most\n", still ? "missed" : "are where they were sent", rest, all / 60, most);
        purr_world_free(&w);
    }
}
