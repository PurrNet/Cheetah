// What the bridge says changed (purr_unreal.h, "Showing classes") against everything read again each frame, over a game in
// which all of it changes (tests/shown): `shown <purr_unreal> <game folder> <a command that builds it with MORE defined>`.
// An Actor is a slot here: its fields as text, its place, its owner.

#if !defined(_WIN32) && !defined(_DEFAULT_SOURCE)
#define _DEFAULT_SOURCE // clock_gettime under strict C
#endif

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "program.h"

#define SLOTS 2048u
#define CLASSES 5u
#define WORDS 768

static const char *const names[CLASSES] = {"Base", "Derived", "Part", "Other", "Mark"}; // Base before what derives from it
static purr_unreal_class classes[CLASSES] = {{.refers = false}, {.refers = true}, {.part = true}, {.refers = false}, {.part = true}};

typedef struct one {
    uint64_t birth, lineage;
    bool held, goes; // `goes`: it's said to, and what it was may have another by now
    uint32_t class_index;
    char fields[CLASSES][WORDS];
    purr_unreal_place places[8]; // Its own and what it's under
    int depth;
    int32_t owner;
    uint8_t mine;
} one;

static one all[SLOTS];
static const purr_unreal_api *api;
static purr_unreal_match *m;
static uint32_t said, came, gone; // Of the last frame: how much there was to do
static uint32_t turned;           // How many turned into something else, of all frames
static int waited[SLOTS];

static struct { uint64_t birth, lineage; int32_t at; bool verified; } later[SLOTS]; // The events for those that wait
static uint32_t laters, heard_late, heard_at_once;

static int slot_of(const uint64_t birth, const uint64_t lineage)
{
    for (uint32_t i = 0; i < SLOTS; i++)
        if (all[i].held && !all[i].goes && all[i].birth == birth && all[i].lineage == lineage) return (int)i;
    return -1;
}

static void add(char *text, const char *format, ...) __attribute__((format(printf, 2, 3)));
static void add(char *text, const char *format, ...)
{
    const size_t used = strlen(text);
    va_list args;
    va_start(args, format);
    vsnprintf(text + used, WORDS - used, format, args);
    va_end(args);
}

static const uint8_t *entry(const uint8_t *handle, uint32_t *size)
{
    const uint8_t *bytes = NULL;
    return api->bytes(m, handle, &bytes, size) ? bytes : (*size = 0, NULL);
}

static int32_t whole(const uint8_t *at)
{
    int32_t v;
    memcpy(&v, at, sizeof v);
    return v;
}

static const uint8_t *field(const char *type, const char *name, const uint8_t *value)
{
    purr_unreal_field f = {0};
    if (!api->field(m, api->type(m, type), name, &f)) check(false, name);
    return value + f.offset;
}

// A row as FPurrMirror would copy it: texts, lists and maps by what's in them, an entity as the Actor that shows it
static void write_row(char *text, const uint32_t class, const uint8_t *value)
{
    uint32_t size;
    const uint8_t *bytes;
    text[0] = '\0';
    if (class == 0) {
        bytes = entry(field("Base", "name", value), &size);
        add(text, "%d %d %.*s", whole(field("Base", "age", value)), *field("Base", "lit", value), (int)size, (const char *)bytes);
    } else if (class == 1) {
        uint64_t target[2];
        memcpy(target, field("Derived", "target", value), sizeof target);
        add(text, "%d ->%d", whole(field("Derived", "rank", value)), slot_of(target[0], target[1]));
        purr_unreal_field notes = {0};
        api->field(m, api->type(m, "Derived"), "notes", &notes);
        bytes = entry(value + notes.offset, &size);
        for (uint32_t i = 0; notes.element_size && i < size / notes.element_size; i++) {
            const uint8_t *note = bytes + i * notes.element_size;
            uint32_t letters;
            const uint8_t *said_by = entry(field("Note", "text", note), &letters);
            add(text, " [%.*s %d]", (int)letters, (const char *)said_by, whole(field("Note", "weight", note)));
        }
    } else if (class == 2) {
        float heat;
        memcpy(&heat, field("Part", "heat", value), sizeof heat);
        add(text, "%g", (double)heat);
        bytes = entry(field("Part", "words", value), &size);
        const uint32_t words = size >= 8 ? (uint32_t)whole(bytes) : 0;
        for (uint32_t i = 0; i < words; i++) {
            uint32_t letters;
            const uint8_t *word = entry(bytes + 8 + (words * 4 + 7) / 8 * 8 + i * 8, &letters);
            add(text, " %d:%.*s", whole(bytes + 8 + i * 4), (int)letters, (const char *)word);
        }
        bytes = entry(field("Part", "numbers", value), &size);
        for (uint32_t i = 0; i < size / 4; i++) add(text, " %d", whole(bytes + i * 4));
    } else if (class == 3) add(text, "%d", whole(field("Other", "only", value)));
    else add(text, "marked");
}

static int place_of(uint32_t row, purr_unreal_place out[8])
{
    int depth = 0;
    for (; row != PURR_UNREAL_NONE && depth < 8; row = out[depth++].parent)
        if (!api->place(m, row, &out[depth])) return 0;
    for (int i = 0; i < depth; i++) out[i].parent = 0; // A row's number, which others coming changes
    return depth;
}

// Each event is heard once: by what is held, or once that is, where it came before it. FPurrMirror::Hear
static bool hears(void)
{
    const uint32_t type = api->type(m, "Said");
    purr_unreal_event event;
    while (api->event(m, &event)) {
        if (event.type != type) continue;
        uint32_t size, k = 0;
        const int32_t at = whole(field("Said", "at", event.value));
        const char *what = (const char *)entry(field("Said", "what", event.value), &size);
        char want[32];
        const int letters = snprintf(want, sizeof want, "said %d", at);
        if (size != (uint32_t)letters || memcmp(what, want, size) != 0) return printf("     an event says %.*s, not %s\n", (int)size, what, want), false;
        while (k < laters && (later[k].birth != event.birth || later[k].lineage != event.lineage || later[k].at != at || later[k].verified != (event.verified != 0))) k++;
        if ((k < laters) != (event.again != 0)) return printf("     %s is heard %s\n", want, event.again ? "again, and nobody asked" : "a second time"), false;
        const bool held = slot_of(event.birth, event.lineage) >= 0, waits = !held && api->later(m, event.birth, event.lineage);
        if (waits && k == laters && laters < SLOTS) {
            later[laters].birth = event.birth;
            later[laters].lineage = event.lineage;
            later[laters].at = at;
            later[laters++].verified = event.verified != 0;
        }
        if (k < laters && !waits) later[k] = later[--laters];
        heard_late += held && event.again;
        heard_at_once += held && !event.again;
    }
    for (uint32_t k = 0; k < laters; k++)
        if (slot_of(later[k].birth, later[k].lineage) >= 0) return printf("     said %d isn't heard\n", later[k].at), false;
    return true;
}

static void learn(const bool anew)
{
    api->type(m, "Said");
    for (uint32_t c = 0; c < CLASSES; c++) classes[c].type = api->type(m, names[c]);
    api->follow(m, classes, CLASSES, anew);
}

static uint32_t row_at(const purr_unreal_rows *rows, const uint32_t k)
{
    uint32_t row;
    memcpy(&row, rows->rows + (size_t)k * sizeof row, sizeof row);
    return row;
}

static bool complain(const char *what, const one *is, const char *got, const char *want)
{
    printf("     %s of %llx/%llx: \"%s\", not \"%s\"\n", what, (unsigned long long)is->birth, (unsigned long long)is->lineage, got, want);
    return false;
}

// Every entity and row of the packet, against what's held
static bool agrees(const int frame)
{
    static char want[WORDS];
    static int last[16384]; // The last class each row has
    const uint32_t entities = api->entity_count(m);
    bool same = true;
    for (uint32_t row = 0; row < entities && row < 16384; row++) last[row] = -1;
    for (uint32_t pass = 0; pass < 2; pass++) // First who has one of the classes that isn't a part's
        for (uint32_t c = 0; c < CLASSES; c++) {
            purr_unreal_rows rows;
            if ((!pass && classes[c].part) || !api->rows(m, classes[c].type, &rows)) continue;
            for (uint32_t k = 0; same && k < rows.count; k++) {
                const uint32_t row = row_at(&rows, k);
                purr_unreal_entity e;
                if (!api->entity(m, row, &e) || e.local) continue;
                if (!pass) {
                    last[row] = (int)c;
                    continue;
                }
                const int slot = last[row] < 0 ? -1 : slot_of(e.birth, e.lineage);
                if (slot < 0) continue; // Not shown, or waiting
                write_row(want, c, rows.values + (size_t)k * rows.stride);
                if (strcmp(want, all[slot].fields[c]) != 0) same = complain(names[c], &all[slot], all[slot].fields[c], want);
            }
        }
    for (uint32_t i = 0; same && i < SLOTS; i++) { // ...as what it is, and with nothing of what it has no more
        const uint32_t row = all[i].held && !all[i].goes ? api->find(m, all[i].birth, all[i].lineage) : PURR_UNREAL_NONE;
        if (row != PURR_UNREAL_NONE && row < 16384 && last[row] != (int)all[i].class_index)
            same = complain("the class", &all[i], names[all[i].class_index], last[row] < 0 ? "none" : names[last[row]]);
        for (uint32_t c = 0; same && row != PURR_UNREAL_NONE && row < 16384 && last[row] >= 0 && c < CLASSES; c++)
            if (all[i].fields[c][0] && !api->has(m, row, names[c])) same = complain(names[c], &all[i], all[i].fields[c], "");
    }
    for (uint32_t row = 0; same && row < entities && row < 16384; row++) {
        purr_unreal_entity e;
        if (last[row] < 0 || !api->entity(m, row, &e)) continue;
        const int slot = slot_of(e.birth, e.lineage);
        if (slot < 0) continue;
        purr_unreal_place places[8];
        const int depth = place_of(row, places);
        if (depth && (depth != all[slot].depth || memcmp(places, all[slot].places, (size_t)depth * sizeof *places) != 0)) same = complain("the place", &all[slot], "another", "it");
        int32_t owner = 0;
        api->read(m, row, "Owner", "player", &owner, sizeof owner);
        if (owner != all[slot].owner || e.mine != all[slot].mine) same = complain("the owner", &all[slot], "another", "it");
    }
    if (!same) printf("     in frame %d\n", frame);
    return same;
}

static const uint8_t *value_of(const purr_unreal_rows *rows, const uint32_t k)
{
    return rows->values + (size_t)k * rows->stride;
}

// Components no class shows, first asked for by name in the middle of a frame: they're this frame's, and what was handed
// out of it before stays as it was
static int aside; // The next frame does so: 1, or 2 once they're known
static bool asides(void)
{
    static uint8_t before[1 << 20];
    static int asked;
    purr_unreal_rows bases, first, second, local;
    const uint32_t type = api->type(m, "Aside"), looks = api->type(m, "Aside.local"), other = api->type(m, "Beside");
    purr_unreal_field age = {0}, name = {0}, word = {0}, numbers = {0}, looked = {0};
    if (!api->field(m, type, "age", &age) || !api->field(m, type, "name", &name) || !api->field(m, looks, "looks", &looked)
        || !api->field(m, other, "word", &word) || !api->field(m, other, "numbers", &numbers) || numbers.element_size != 4) return false;
    if (!api->rows(m, classes[0].type, &bases) || (size_t)bases.count * bases.stride > sizeof before) return false;
    memcpy(before, bases.values, (size_t)bases.count * bases.stride);
    if (asked++) { // As `read` asks for it, too
        if (!api->rows(m, type, &first)) return false;
    } else {
        int32_t is = -1;
        for (uint32_t row = 0; row < api->entity_count(m) && is < 0; row++) api->read(m, row, "Aside", "age", &is, sizeof is);
        if (is < 0 || !api->rows(m, type, &first)) return false;
    }
    if (!api->rows(m, other, &second) || !api->rows(m, looks, &local)) return false;
    if (first.count < 20 || second.count < 20 || local.count != first.count) return false;
    char want[32];
    uint32_t size;
    for (uint32_t k = 0; k < first.count; k++) {
        const uint8_t *is = value_of(&first, k), *said_as = entry(is + name.offset, &size);
        snprintf(want, sizeof want, "aside %d", whole(is + age.offset));
        if (size != strlen(want) || memcmp(said_as, want, size) != 0 || !api->has(m, row_at(&first, k), "Aside")) return false;
        const int32_t now = whole(value_of(&local, k) + looked.offset);
        if (row_at(&local, k) != row_at(&first, k) || now != whole(is + age.offset) + 1) return false;
    }
    for (uint32_t k = 0; k < second.count; k++) {
        const uint8_t *is = value_of(&second, k), *said_as = entry(is + word.offset, &size);
        char word_of[32];
        snprintf(word_of, sizeof word_of, "%.*s", size < 31 ? (int)size : 0, (const char *)said_as);
        const int from = size > 7 ? atoi(word_of + 7) : -1;
        snprintf(want, sizeof want, "beside %d", from);
        if (size != strlen(want) || memcmp(said_as, want, size) != 0) return false;
        const uint8_t *has = entry(is + numbers.offset, &size);
        if (size != 8 || whole(has) != from || whole(has + 4) != from + 1) return false;
    }
    return memcmp(before, bases.values, (size_t)bases.count * bases.stride) == 0;
}

// FPurrMirror::Update. One in five is held only the third time it's said to have come, as a streamed level's is
static bool update(const int frame)
{
    purr_unreal_changes now;
    said = came = gone = 0;
    if (!api->changes(m, &now)) return false;
    said = now.came_count + now.gone_count + now.moved_count + now.owned_count;
    if (aside && !asides()) return printf("     what no class shows isn't read whole\n"), false;
    aside = 0;
    for (uint32_t i = 0; i < now.gone_count; i++) all[now.gone[i]].goes = true;
    for (uint32_t i = 0; i < now.came_count; i++) {
        const uint32_t slot = now.came[i];
        const purr_unreal_shown *is = &now.shown[slot];
        purr_unreal_entity e;
        if (slot >= SLOTS || all[slot].held || !api->entity(m, is->row, &e) || e.birth != is->birth || e.lineage != is->lineage || e.local) return false;
        if (i && now.shown[now.came[i - 1]].row >= is->row) return false;
        if (is->lineage % 5 == 0 && ++waited[slot] < 3) continue;
        for (uint32_t c = CLASSES; c-- > 0;) // The last it has that isn't a part's
            if (!classes[c].part && api->has(m, is->row, names[c])) {
                if (c != is->class_index) return false;
                break;
            }
        waited[slot] = 0;
        all[slot] = (one){.birth = is->birth, .lineage = is->lineage, .held = true, .class_index = is->class_index, .owner = is->owner, .mine = is->mine};
        all[slot].depth = place_of(is->row, all[slot].places);
        api->hold(m, slot);
        came++;
    }
    for (uint32_t c = 0; c < CLASSES; c++) {
        purr_unreal_values rows;
        api->values(m, classes[c].type, &rows);
        said += rows.count;
        for (uint32_t i = 0; i < rows.count; i++) {
            if (!all[rows.slots[i]].held) return false;
            write_row(all[rows.slots[i]].fields[c], c, rows.values[i]);
        }
        const uint32_t *slots, none = api->lost(m, classes[c].type, &slots);
        for (uint32_t i = 0; i < none; i++) {
            if (!all[slots[i]].held || api->has(m, now.shown[slots[i]].row, names[c])) return false;
            all[slots[i]].fields[c][0] = '\0';
        }
        said += none;
    }
    for (uint32_t i = 0; i < now.owned_count; i++) {
        all[now.owned[i]].owner = now.shown[now.owned[i]].owner;
        all[now.owned[i]].mine = now.shown[now.owned[i]].mine;
    }
    for (uint32_t i = 0; i < now.moved_count; i++) {
        purr_unreal_place places[8];
        const int depth = place_of(now.shown[now.moved[i]].row, places);
        if (!depth) continue; // It has none any more, and stays
        memcpy(all[now.moved[i]].places, places, sizeof places);
        all[now.moved[i]].depth = depth;
    }
    const bool same = hears() && agrees(frame);
    for (uint32_t i = 0; i < now.gone_count; i++) {
        const one *is = &all[now.gone[i]];
        const uint32_t row = is->held ? api->find(m, is->birth, is->lineage) : PURR_UNREAL_NONE;
        if (!is->held || is->birth != now.shown[now.gone[i]].birth) return false;
        turned += row != PURR_UNREAL_NONE; // What it is now is held against the match in `agrees`
        all[now.gone[i]].held = all[now.gone[i]].goes = false;
        waited[now.gone[i]] = 0;
        gone++;
    }
    for (uint32_t i = 0; i < SLOTS; i++)
        if (all[i].held && api->find(m, all[i].birth, all[i].lineage) == PURR_UNREAL_NONE) return complain("nothing", &all[i], "held", "gone");
    return same;
}

static bool beside; // Each frame on the simulation's own thread (frame_begin), as a game with Separate Thread on has them

static bool frame_of(void)
{
    if (!beside) return api->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
    const uint32_t had = api->entity_count(m);
    uint64_t birth = 0, lineage = 0;
    purr_unreal_entity first = {0};
    if (had) api->entity(m, 0, &first);
    birth = first.birth, lineage = first.lineage;
    if (!api->frame_begin(m, 1.0f / 60.0f, 1280, 720, NULL)) return printf("     no thread for a frame\n"), false;
    // What is read before it is shown is the last one's, however far it is
    const bool same = api->entity_count(m) == had && (!had || api->find(m, birth, lineage) != PURR_UNREAL_NONE);
    const bool ran = api->frame_ready(m, true) == PURR_UNREAL_SHOWN;
    return (same || (printf("     the frame before changed while the next one ran\n"), false)) && ran;
}

static bool frames(const int count, uint32_t *most)
{
    static int frame;
    if (most) *most = 0;
    for (int i = 0; i < count; i++) {
        if (!frame_of()) return printf("     %s\n", api->last_error(m)), false;
        if (!update(++frame)) return false;
        if (most && said > *most) *most = said;
    }
    return true;
}

static void rest(const bool on, const int32_t come)
{
    char why[512] = "";
    const uint8_t rests = on;
    const purr_unreal_value values[] = {{.data = &rests, .size = 1}, {.data = &come, .size = 4}};
    const bool sent = api->command(m, "Rest", 0, 0, values, 2, why, sizeof why);
    if (!sent) printf("     %s\n", why);
    check(sent, on ? "the game is told to rest" : "and to go on");
}

static uint32_t held(void)
{
    uint32_t count = 0;
    for (uint32_t i = 0; i < SLOTS; i++) count += all[i].held;
    return count;
}

// How many of the match's have one of the classes that isn't a part's
static uint32_t due(void)
{
    uint32_t count = 0;
    for (uint32_t row = 0; row < api->entity_count(m); row++) {
        purr_unreal_entity e;
        bool has = false;
        for (uint32_t c = 0; c < CLASSES; c++) has = has || (!classes[c].part && api->has(m, row, names[c]));
        count += has && api->entity(m, row, &e) && !e.local;
    }
    return count;
}

int main(const int argc, char **argv)
{
    beside = argc == 5;
    api = argc == 4 || beside ? load_bridge(argv[1]) : NULL;
    if (!api) return 2;
    char why[1024] = "";
    m = api->open(argv[2], "", PURR_UNREAL_PLAYER, "", "", why, sizeof why);
    if (!m) return printf("FAIL %s\n", why), 1;
    api->request(m, PURR_UNREAL_START, NULL, 0);
    api->keep(m, 20);
    for (int i = 0; i < 4; i++) api->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
    purr_unreal_changes none;
    check(!api->changes(m, &none) && !none.came_count, "nothing is said before it's asked for");
    learn(true);
    uint32_t most = 0;
    check(frames(40, NULL) && held() > 200, "what's said has changed is all that did");
    aside = 1;
    check(frames(1, NULL), "a component no class shows is read by name in the frame that first asks for it, in its midst");
    aside = 1;
    check(frames(1, NULL), "and in the next one's");
    uint32_t who[2] = {0};
    check(api->players(m, who, 2) == 1 && who[0], "so is who is in the match");
    check(frames(1, NULL) && api->players(m, who, 2) == 1, "and in the next one's");
    check(frames(1460, NULL) && held() > 200, "for 1,500 frames");
    check(turned > 100, "one that turns into another class goes, and comes again as that");
    check(heard_late > 20 && heard_at_once > 100, "an event for one that isn't held yet is heard once it is");

    rest(true, 0);
    check(frames(20, NULL) && frames(60, &most) && most == 0, "and nothing where nothing did");
    uint32_t slot = 0; // Of one that has its Base now
    while (slot < SLOTS - 1 && !(all[slot].held && api->has(m, api->find(m, all[slot].birth, all[slot].lineage), names[0]))) slot++;
    strcpy(all[slot].fields[0], "written over");
    api->again(m, slot);
    check(frames(1, NULL) && said >= 3, "one is said whole where that's asked");
    check(frames(5, &most) && most == 0, "once");
    learn(false);
    check(frames(1, NULL) && said >= due() * 3 && !came, "and all are, to classes learnt again");
    memset(all, 0, sizeof all);
    learn(true);
    check(frames(3, NULL) && held() == due(), "each comes again to who starts anew");
    const uint32_t had = held();
    rest(true, 100);
    check(frames(6, NULL) && held() > had + 80, "a hundred at once come");

    purr_unreal_travel travel;
    rest(false, 0);
    check(frames(300, NULL), "on it goes");
    api->travel(m, &travel);
    bool shows = api->pause(m, true);
    for (uint32_t i = 0; i < 60 && shows; i++) shows = api->show(m, travel.first + i * 7919 % (travel.last - travel.first)) && frames(1, NULL);
    check(shows, "any tick kept is shown, one after another");
    check(api->go_on(m) && api->pause(m, false) && frames(120, NULL), "and gone on from");

    const uint64_t build = api->build(m);
#ifdef _WIN32
    snprintf(why, sizeof why, "\"%s\"", argv[3]); // cmd takes the first and the last of a line's quotes away
#else
    snprintf(why, sizeof why, "%s", argv[3]);
#endif
    check(system(why) == 0, "the game builds with another field");
    uint32_t kept = 0;
    bool swapped = false;
    for (int i = 0; i < 600 && !swapped; i++) {
        if (!frame_of()) break;
        swapped = api->build(m) != build;
        if (!swapped && !update(-i)) break;
        if (!swapped) kept = held();
    }
    check(swapped && !api->changes(m, &none), "it's swapped in, and nothing is said until it's learnt");
    learn(false);
    laters = 0; // The other build's
    check(update(0) && came < 20 && gone < 20 && held() + 20 > kept, "those that were shown still are");
    check(frames(5, NULL), "and it goes on");
    aside = 1;
    check(frames(1, NULL), "with what's asked for by name");
    check(frames(300, NULL), "from there");
    api->close(m);
    return failed ? 1 : 0;
}
