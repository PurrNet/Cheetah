// Console lines stay on this machine. Only the usual typed command reaches the match.
// Separate archive member: the release host doesn't link the interpreter or the packet reader for it.
#include "embedded.h"

#ifdef PURR_NO_CONSOLE
// The same statically linked Godot bridge is used by both iOS builds.
const char *purr_embed_console(purr_embed *e, const char *line, uint32_t complete)
{
    (void)e;
    (void)line;
    (void)complete;
    return "";
}
#else
#include "purr/embed_view.h"

#include <ctype.h>
#include <errno.h>
#include "console_math.h"
#include <float.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static purr_view_schema *catalog;

static char reply[16384];
static size_t used;

static void say(const char *fmt, ...)
{
    if (used >= sizeof reply - 1) return;
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(reply + used, sizeof reply - used, fmt, args);
    va_end(args);
    if (n > 0) used += (size_t)n;
    if (used >= sizeof reply) {
        size_t end = sizeof reply - 6;
        while ((reply[end] & 0xc0) == 0x80) --end;
        strcpy(reply + end, "\n...");
    }
}

static bool matches(const char *s, const char *part, bool prefix)
{
    while (*part) {
        if (tolower((unsigned char)*s) != tolower((unsigned char)*part)) return false;
        ++s;
        ++part;
    }
    return prefix || !*s;
}

// Entries belong to the development host, never to the game's schema. No packet, entity or tick.
typedef struct local_command {
    purr_view_named name; // First so a local named entry can be cast back to its signature.
    purr_view_type type;
    purr_view_field *fields;
    purr_view_enum *enums;
    char text[];
} local_command;

static local_command **locals;
static uint32_t local_count;

static const purr_view_named *command_at(uint32_t i)
{
    return i < catalog->command_count ? &catalog->commands[i] : &locals[i - catalog->command_count]->name;
}

static const purr_view_type *command_type(const purr_view_named *cmd)
{
    return cmd->type_id == UINT32_MAX ? &((const local_command *)cmd)->type : purr_view_schema_type(catalog, cmd->type_id);
}

static void free_local(local_command *cmd)
{
    if (cmd->enums)
        for (uint32_t i = 0; i < cmd->type.field_count; ++i) free((void *)cmd->enums[i].members);
    free(cmd->fields);
    free(cmd->enums);
    free(cmd);
}

static void clear_locals(void)
{
    for (uint32_t i = 0; i < local_count; ++i) free_local(locals[i]);
    free(locals);
    locals = NULL;
    local_count = 0;
}

static bool local_field(purr_view_field *f, char *type, purr_view_enum *en)
{
    f->type_name = type;
    f->dim = 1;
    f->ref = -1;
    char *values = strchr(type, '=');
    if (values) {
        *values++ = 0;
        if (!*type || !*values) return false;
        f->kind = PURR_VIEW_FIELD_ENUM;
        f->ref = -2;
        uint32_t n = 1;
        for (char *p = values; *p; ++p) if (*p == ',') ++n;
        purr_view_enum_member *members = calloc(n, sizeof *members);
        if (!members) return false;
        en->members = members;
        en->name = type;
        for (char *word = values; word;) {
            char *next = strchr(word, ',');
            if (next) *next++ = 0;
            if (!*word) return false;
            members[en->member_count++].name = word;
            word = next;
        }
        return true;
    }
    static const struct { const char *name; purr_view_field_kind kind; } kinds[] = {
        {"string", PURR_VIEW_FIELD_TEXT}, {"bool", PURR_VIEW_FIELD_BOOL}, {"byte", PURR_VIEW_FIELD_BYTE},
        {"long", PURR_VIEW_FIELD_LONG}, {"double", PURR_VIEW_FIELD_DOUBLE},
        {"int", PURR_VIEW_FIELD_INT}, {"float", PURR_VIEW_FIELD_FLOAT},
    };
    for (size_t i = 0; i < sizeof kinds / sizeof *kinds; ++i) {
        size_t n = strlen(kinds[i].name);
        if (strncmp(type, kinds[i].name, n)) continue;
        f->kind = kinds[i].kind;
        if (!type[n]) return true;
        if ((f->kind == PURR_VIEW_FIELD_INT || f->kind == PURR_VIEW_FIELD_FLOAT) &&
            type[n] >= '2' && type[n] <= '4' && !type[n+1]) {
            f->dim = (uint32_t)(type[n] - '0');
            return true;
        }
    }
    return false;
}

// A bridge supplies "Type.Method float amount Mode=Single,Burst mode". No user line can register a handler.
static const char *register_local(const char *text)
{
    if (!*text || strpbrk(text, "\r\n\t\"")) return "Invalid local command signature.";
    local_command *cmd = calloc(1, sizeof *cmd + strlen(text) + 1);
    if (!cmd) return "Cannot allocate local command.";
    char *words[129], *p = strcpy(cmd->text, text);
    unsigned n = 0;
    while (p) {
        char *next = strchr(p, ' ');
        if (next) *next++ = 0;
        if (!*p || n == 129) goto invalid;
        words[n++] = p;
        p = next;
    }
    const char *dot = strrchr(words[0], '.');
    if (!dot || dot == words[0] || !dot[1] || !(n & 1u)) goto invalid;
    cmd->name = (purr_view_named){.name = words[0], .type_id = UINT32_MAX, .dev = true, .target = -1};
    cmd->type.field_count = n / 2;
    if (n > 1) {
        cmd->fields = calloc(n / 2, sizeof *cmd->fields);
        cmd->enums = calloc(n / 2, sizeof *cmd->enums);
        if (!cmd->fields || !cmd->enums) goto invalid;
        cmd->type.fields = cmd->fields;
        for (unsigned i = 0; i < n / 2; ++i) {
            cmd->fields[i].name = words[2*i+2];
            if (!local_field(&cmd->fields[i], words[2*i+1], &cmd->enums[i])) goto invalid;
        }
    }
    for (uint32_t i = 0; i < local_count; ++i) {
        if (!matches(locals[i]->name.name, words[0], false)) continue;
        free_local(cmd);
        return "Duplicate local command. Give each method a distinct name.";
    }
    local_command **grown = realloc(locals, (local_count + 1u) * sizeof *locals);
    if (!grown) goto invalid;
    locals = grown;
    locals[local_count++] = cmd;
    return "";
invalid:
    free_local(cmd);
    return "Invalid local signature. Use numbers, bool, string, vectors or enums.";
}

static const char *short_name(const purr_view_schema *s, const purr_view_named *cmd)
{
    const char *name = cmd->name;
    if (cmd->type_id == UINT32_MAX) return strrchr(name, '.') + 1;
    if (cmd->target >= 0) {
        const purr_view_type *t = purr_view_schema_type(s, (uint32_t)cmd->target);
        if (t && matches(name, t->name, true) && name[strlen(t->name)] == '_') return name + strlen(t->name) + 1;
    }
    const char *under = strchr(name, '_');
    return under && under[1] ? under + 1 : name;
}

static void signature(const purr_view_schema *s, const purr_view_named *cmd)
{
    const purr_view_type *t = command_type(cmd);
    const char *name = short_name(s, cmd);
    say("%s(", name);
    for (uint32_t i = 0; i < t->field_count; ++i)
        say("%s%s %s", i ? ", " : "", t->fields[i].type_name, t->fields[i].name);
    say(")");
    if (name != cmd->name) say("  %s", cmd->name);
    if (cmd->type_id == UINT32_MAX) say("  [local]");
    if (cmd->owned) say("  [owner]");
}

static bool snapshot(purr_embed *e, purr_view_packet *pkt)
{
    uint32_t size;
    const uint8_t *raw = purr_embed_inspect(e, &size);
    if (raw && purr_view_packet_open(pkt, raw, size, NULL, 0) && pkt->in_match) return true;
    say("Start a match first.");
    return false;
}

static void identity(char *out, size_t size, const purr_view_entity *ent)
{
    snprintf(out, size, "@%llx:%llx", (unsigned long long)ent->birth, (unsigned long long)ent->lineage);
}

static void inspect_field(const purr_view_packet *pkt, const purr_view_field *f, const uint8_t *v, uint32_t size)
{
    say(" %s=", f->name);
    int32_t x;
    int64_t l;
    float y;
    double d;
    purr_view_str text;
    if (f->kind == PURR_VIEW_FIELD_TEXT && purr_view_read_field_string(pkt, v, size, f, &text))
        say("\"%.*s\"", (int)text.size, text.data ? text.data : "");
    else if (f->kind == PURR_VIEW_FIELD_LONG && purr_view_read_i64(v, size, f->offset, &l)) say("%lld", (long long)l);
    else if (f->kind == PURR_VIEW_FIELD_BOOL && f->offset < size) say("%s", v[f->offset] ? "true" : "false");
    else if (f->kind == PURR_VIEW_FIELD_BYTE && f->offset < size) say("%u", (unsigned)v[f->offset]);
    else if (f->kind == PURR_VIEW_FIELD_ENUM && f->size <= 4 && f->offset + f->size <= size) {
        x = 0;
        memcpy(&x, v + f->offset, f->size); // As wide as its enum says: `enum Grip : byte`
        say("%d", (int)x);
    } else if (f->kind == PURR_VIEW_FIELD_FLOAT || f->kind == PURR_VIEW_FIELD_DOUBLE || f->kind == PURR_VIEW_FIELD_INT) {
        for (uint32_t i = 0; i < f->dim; ++i) {
            if (i) say(",");
            uint32_t at = f->offset + i * (f->kind == PURR_VIEW_FIELD_DOUBLE ? 8u : 4u);
            if (f->kind == PURR_VIEW_FIELD_DOUBLE && purr_view_read_f64(v, size, at, &d)) say("%g", d);
            else if (f->kind == PURR_VIEW_FIELD_FLOAT && purr_view_read_f32(v, size, at, &y)) say("%g", (double)y);
            else if (purr_view_read_i32(v, size, at, &x)) say("%d", (int)x);
        }
    } else say("<%s>", f->type_name);
}

static bool entities(purr_embed *e, const purr_view_schema *s, const char *which)
{
    purr_view_packet pkt;
    if (!snapshot(e, &pkt)) return false;
    for (uint32_t i = 0; i < pkt.entity_count && used < sizeof reply - 1; ++i) {
        purr_view_entity ent;
        if (!purr_view_packet_entity(&pkt, i, &ent) || (ent.flags & PURR_VIEW_ENTITY_LOCAL)) continue;
        char id[40], row[16];
        identity(id, sizeof id, &ent);
        snprintf(row, sizeof row, "%u", i);
        if (which && strcmp(row, which) && strcmp(id, which)) continue;
        say("%s%s %s%s", used ? "\n" : "", row, id, ent.flags & PURR_VIEW_ENTITY_OWNED_BY_ME ? " (mine)" : "");
        purr_view_section_iter it;
        purr_view_section sec;
        purr_view_section_iter_begin(&it, &pkt);
        while (purr_view_section_iter_next(&it, &sec)) {
            if (sec.kind != PURR_PACKET_COMPONENT) continue;
            const uint8_t *v = purr_view_section_value_for_entity(&sec, i);
            const purr_view_type *t = purr_view_schema_type(s, sec.type_id);
            if (!v || !t) continue;
            say("%s%s", which ? "\n" : " ", t->name);
            if (which) for (uint32_t k = 0; k < t->field_count; ++k) inspect_field(&pkt, &t->fields[k], v, sec.stride);
        }
    }
    if (used) return true;
    say("No matching entity. Use entities to see the current list.");
    return false;
}

typedef struct choices choices;
static bool offer(choices *c, const char *word);

static bool target(purr_embed *e, const purr_view_named *cmd, const char *which, purr_view_entity *selected, choices *c)
{
    if (cmd && cmd->target == -1) return true;
    purr_view_packet pkt;
    if (!snapshot(e, &pkt)) return false;
    purr_view_section sec;
    const bool any = !cmd || cmd->target < 0;
    uint32_t count = any ? pkt.entity_count : purr_view_packet_component(&pkt, (uint32_t)cmd->target, &sec) ? sec.count : 0;
    uint32_t found = 0;
    char first[40] = "";
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t row = i;
        const uint8_t *value;
        if (!any && !purr_view_section_row(&sec, i, &row, &value)) continue;
        purr_view_entity ent;
        if (!purr_view_packet_entity(&pkt, row, &ent) || (ent.flags & PURR_VIEW_ENTITY_LOCAL)) continue;
        if (cmd && cmd->owned && !(ent.flags & PURR_VIEW_ENTITY_OWNED_BY_ME)) continue;
        char id[40];
        identity(id, sizeof id, &ent);
        if (c) { offer(c, id); continue; }
        if (which && strcmp(which, id)) continue;
        if (!found) {
            *selected = ent;
            strcpy(first, id);
        } else {
            if (found == 1) say("Choose a target. Press Space then Tab, or append one of\n%s", first);
            say("\n%s", id);
        }
        ++found;
    }
    if (c) return true;
    if (!found) say("No matching %sentity. Use entities to list them.", cmd->owned ? "owned " : "");
    return found == 1;
}

static const purr_view_enum *enum_of(const purr_view_field *f)
{
    if (f->ref == -2) {
        for (uint32_t i = 0; i < local_count; ++i)
            for (uint32_t j = 0; j < locals[i]->type.field_count; ++j)
                if (f == &locals[i]->fields[j]) return &locals[i]->enums[j];
        return NULL;
    }
    return f->ref >= 0 ? purr_view_schema_enum(catalog, (uint32_t)f->ref) : purr_view_schema_find_enum(catalog, f->type_name);
}

// Hints, bindings and execution all use the same conversion. Only execution fills a packet or emits host arguments.
static const char *argument(const purr_view_field *f, const char *text, purr_view_command_builder *b, uint32_t i, bool emit)
{
    const char *failed = "Value does not fit the command.";
    if (f->kind == PURR_VIEW_FIELD_TEXT) {
        if (emit) say("%s", text);
        return !b || purr_view_cmd_set_cstr_at(b, i, text) ? NULL : failed;
    }
    if (f->kind == PURR_VIEW_FIELD_BOOL) {
        const bool yes = matches(text, "true", false) || !strcmp(text, "1");
        if (!yes && !matches(text, "false", false) && strcmp(text, "0")) return "Use true or false.";
        if (emit) say("%s", yes ? "true" : "false");
        return !b || purr_view_cmd_set_bool_at(b, i, yes) ? NULL : failed;
    }
    if (f->kind == PURR_VIEW_FIELD_ENUM) {
        const purr_view_enum *en = enum_of(f);
        const purr_view_enum_member *member = NULL;
        for (uint32_t k = 0; en && k < en->member_count; ++k) {
            if (!strcmp(text, en->members[k].name)) { member = &en->members[k]; break; }
            if (matches(en->members[k].name, text, false)) member = &en->members[k];
        }
        if (!member) return "Choose a member with Tab.";
        if (emit) say("%s", member->name);
        return !b || purr_view_cmd_set_enum_at(b, i, member->value) ? NULL : failed;
    }
    if (f->kind == PURR_VIEW_FIELD_LONG) {
        // Preserve the full signed 64-bit range for literal IDs.
        char *end;
        errno = 0;
        const long long v = strtoll(text, &end, 10);
        if (end != text && !*end && !errno) {
            if (emit) say("%lld", v);
            return !b || purr_view_cmd_set_i64_at(b, i, v) ? NULL : failed;
        }
    }
    if (f->kind != PURR_VIEW_FIELD_INT && f->kind != PURR_VIEW_FIELD_FLOAT && f->kind != PURR_VIEW_FIELD_BYTE &&
        f->kind != PURR_VIEW_FIELD_LONG && f->kind != PURR_VIEW_FIELD_DOUBLE) return "Send this type from game code.";
    if (!f->dim || f->dim > 4) return failed;
    console_expression x = {text, NULL};
    uint32_t lanes[4];
    double wide[4];
    for (uint32_t k = 0; k < f->dim; ++k) {
        const double value = expression(&x, 0, 0);
        if (x.error) return x.error;
        if (peek(&x) != (k + 1 == f->dim ? '\0' : ',')) return f->dim > 1 ?
            "Separate vector components with commas." : "Use a number or an arithmetic expression.";
        if (*x.at) ++x.at;
        if (emit && k) say(",");
        if (f->kind == PURR_VIEW_FIELD_DOUBLE) {
            if (emit) say("%.17g", value);
            wide[k] = value;
            continue;
        }
        if (f->kind == PURR_VIEW_FIELD_FLOAT) {
            if (purr_abs_d(value) > FLT_MAX) return "Float is out of range.";
            const float v = (float)value;
            if (emit) say("%.9g", (double)v);
            memcpy(&lanes[k], &v, sizeof v);
            continue;
        }
        if (value != purr_trunc_d(value)) return "Expected a whole number.";
        if (emit) say("%.0f", value == 0 ? 0.0 : value);
        if (f->kind == PURR_VIEW_FIELD_BYTE) {
            if (value < 0 || value > 255) return "Use 0 through 255.";
            return !b || purr_view_cmd_set_u8_at(b, i, (uint8_t)value) ? NULL : failed;
        }
        if (f->kind == PURR_VIEW_FIELD_LONG) {
            if (purr_abs_d(value) >= 0x1p53) return "Enter large integers as exact decimal literals.";
            return !b || purr_view_cmd_set_i64_at(b, i, (int64_t)value) ? NULL : failed;
        }
        if (value < INT32_MIN || value > INT32_MAX) return "Integer is out of range.";
        lanes[k] = (uint32_t)(int32_t)value;
    }
    const bool doubles = f->kind == PURR_VIEW_FIELD_DOUBLE;
    return !b || purr_view_cmd_set_bytes_at(b, i, doubles ? (const void *)wide : lanes, (doubles ? 8 : 4) * f->dim) ? NULL : failed;
}

static bool send_line(purr_embed *e, const purr_view_named *cmd, int n, char **args, bool check)
{
    const purr_view_type *t = command_type(cmd);
    const char *which = NULL;
    if (cmd->target != -1 && n > 0 && args[n - 1][0] == '@' && (uint32_t)n > t->field_count) which = args[--n];
    if ((uint32_t)n != t->field_count) {
        say("Usage  ");
        signature(catalog, cmd);
        if ((uint32_t)n < t->field_count) say("\nMissing %s (%s).", t->fields[n].name, t->fields[n].type_name);
        else say("\nToo many arguments. Quote text containing spaces.");
        return false;
    }
    purr_view_command_builder b = {0};
    purr_view_entity ent = {0};
    const bool local = cmd->type_id == UINT32_MAX;
    if (local && !check) say("~%s", cmd->name);
    bool ok = local || check || purr_view_cmd_begin(&b, catalog, t->id);
    for (int i = 0; ok && i < n; ++i) {
        const purr_view_field *f = &t->fields[i];
        if (local && !check) say("\n");
        const char *why = local && strpbrk(args[i], "\r\n") ? "Use a single line." :
            argument(f, args[i], local || check ? NULL : &b, (uint32_t)i, local && !check);
        if (why) {
            if (local) used = 0;
            say("%s (%s)  %s", f->name, f->type_name, why);
            ok = false;
        }
    }
    if (local && used >= sizeof reply) {
        used = 0;
        say("Local arguments are too long.");
        return false;
    }
    if (local || check) return ok;
    const uint8_t *value;
    uint32_t size;
    ok = ok && target(e, cmd, which, &ent, NULL) && purr_view_cmd_finish(&b, &value, &size) &&
         purr_embed_command(e, t->id, ent.birth, ent.lineage, value, size);
    if (ok) say("Sent %s", cmd->name);
    else if (!used) say("Couldn't send %s. Check the match and payload size.", cmd->name);
    purr_view_cmd_free(&b);
    return ok;
}

enum verb { HELP, ENTITIES, INSPECT, NETWORK, HASH, CALC, BIND, BINDS, UNBIND, GAME };
static const struct { const char *name, *usage, *description; } tools[] = {
    {"help", "[command]", "List commands or show one signature"},
    {"entities", "", "List components, owners and target IDs"},
    {"inspect", "<row or @id>", "Show one entity's fields"},
    {"network", "", "Show ping, ticks and resyncs"},
    {"hash", "", "Show the current world hash"},
    {"calc", "<expression>", "Try (10 + 5) * 2"},
    {"bind", "<F1-F12> <command>", "Save a shortcut for this game"},
    {"binds", "", "List saved shortcuts"},
    {"unbind", "<F1-F12>", "Remove a shortcut"},
};

static void usage(int i)
{
    say("%s%s%s  -  %s", tools[i].name, *tools[i].usage ? " " : "", tools[i].usage, tools[i].description);
}

static enum verb builtin(const char *name)
{
    for (int i = 0; i < GAME; ++i) if (matches(tools[i].name, name, false)) return (enum verb)i;
    return GAME;
}

static const purr_view_named *lookup(const char *name, bool *ambiguous)
{
    const purr_view_named *found = NULL;
    *ambiguous = false;
    for (uint32_t i = 0; i < catalog->command_count + local_count; ++i) {
        const purr_view_named *cmd = command_at(i);
        if (!cmd->dev) continue;
        if (matches(cmd->name, name, false)) { *ambiguous = false; return cmd; }
        if (matches(short_name(catalog, cmd), name, false)) {
            if (found) *ambiguous = true;
            found = cmd;
        }
    }
    return *ambiguous ? NULL : found;
}

#define LINE_SIZE 4096
#define HISTORY 64
#define KEYS 12
#define BIND_SIZE 320
_Static_assert(KEYS * (BIND_SIZE + 5) <= LINE_SIZE, "A complete binding file must fit in one bridge call");

static char bindings[KEYS][BIND_SIZE];
static unsigned openers; // A bit for each of `keys` that opens the console (PURR_CONSOLE_KEYS)
static const char *const keys[KEYS] = {"F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12"};

static int key_index(const char *key)
{
    for (int i = 0; i < KEYS; ++i) if (matches(keys[i], key, false)) return i;
    return -1;
}

// As saved, or as `binds` lists them: one saved before its key opened the console stays, for when it no longer does
static void dump(bool listed)
{
    for (int i = 0; i < KEYS; ++i) {
        if (!*bindings[i]) continue;
        say("%s%s %s", used ? "\n" : "", keys[i], bindings[i]);
        if (listed && openers >> i & 1) say("  (doesn't run: %s opens the console)", keys[i]);
    }
}

static void opens(const char *names)
{
    openers = 0;
    while (*names) {
        const size_t len = strcspn(names, " ");
        char name[8] = "";
        if (len < sizeof name) memcpy(name, names, len);
        const int key = key_index(name);
        if (key >= 0) openers |= 1u << key;
        names += len;
        names += strspn(names, " ");
    }
}

static void restore(char *text)
{
    memset(bindings, 0, sizeof bindings);
    while (*text) {
        char *next = strchr(text, '\n');
        if (next) *next++ = 0;
        char *space = strchr(text, ' ');
        if (space) {
            *space++ = 0;
            const int key = key_index(text);
            if (key >= 0 && strlen(space) < BIND_SIZE && !strchr(space, '\r')) strcpy(bindings[key], space);
        }
        if (!next) break;
        text = next;
    }
}

// Decode quoted values in place, keeping byte offsets into the original for completion and binding.
typedef struct console_line {
    const char *raw;
    char data[LINE_SIZE], *words[68];
    int offsets[68], count;
    bool quoted;
} console_line;

static bool tokenize(console_line *line, const char *text, bool editing)
{
    line->raw = text;
    line->count = 0;
    line->quoted = false;
    char *p = strcpy(line->data, text);
    for (;;) {
        while (isspace((unsigned char)*p)) ++p;
        if (!*p && !editing) return true;
        if (line->count == 68) return false;
        line->offsets[line->count] = (int)(p - line->data);
        char *out = line->words[line->count++] = p;
        int depth = 0;
        while (*p && (depth || line->quoted || !isspace((unsigned char)*p))) {
            if (*p == '"') { line->quoted = !line->quoted; ++p; continue; }
            if (!line->quoted && *p == '(') ++depth;
            if (!line->quoted && *p == ')' && depth) --depth;
            if (*p == '\\' && (p[1] == '"' || p[1] == '\\')) ++p;
            *out++ = *p++;
        }
        const bool end = !*p;
        if (!end) ++p;
        *out = 0;
        if (end) return true;
    }
}

static const char *math_value(char **words, int n, double *value)
{
    char text[LINE_SIZE], *at = text;
    for (int i = 0; i < n; ++i) {
        if (i) *at++ = ' ';
        const size_t size = strlen(words[i]);
        memcpy(at, words[i], size);
        at += size;
    }
    *at = 0;
    return calculate(text, value);
}

static bool execute(purr_embed *e, console_line *line, int start, bool check, bool *save)
{
    char **words = line->words + start;
    const int n = line->count - start;
    const char *name = n ? words[0] : "help";
    const enum verb op = builtin(name);
    if (start && (op == BIND || op == UNBIND || op == BINDS)) {
        say("Bind a game command or a read-only tool.");
        return false;
    }
    if ((op == HELP && n > 2) || (op == INSPECT && n != 2) || (op == CALC && n < 2) ||
        (op == BIND && n < 3) || (op == UNBIND && n != 2) ||
        ((op == ENTITIES || op == NETWORK || op == HASH || op == BINDS) && n > 1)) {
        say("Usage  ");
        usage(op);
        return false;
    }
    switch (op) {
    case HELP:
        if (check && n < 2) return true;
        if (n == 2) {
            const enum verb verb = builtin(words[1]);
            if (verb != GAME) { if (!check) usage(verb); return true; }
            name = words[1];
            break;
        }
        for (int i = 0; i < GAME; ++i) {
            if (i) say("\n");
            usage(i);
        }
        for (uint32_t i = 0; i < catalog->command_count + local_count; ++i) {
            const purr_view_named *cmd = command_at(i);
            if (cmd->dev) { say("\n"); signature(catalog, cmd); }
        }
        return true;
    case ENTITIES:
    case INSPECT:
        return check || entities(e, catalog, op == INSPECT ? words[1] : NULL);
    case NETWORK: {
        if (check) return true;
        purr_embed_status status = {0};
        purr_embed_status_of(e, &status);
        say("Player %u  ping %u ms  verified %u  predicted %u  resyncs %u  sent %.1f KB/s  received %.1f KB/s  again %u ticks/s",
            status.player, status.ping_ms, status.verified_tick, status.predicted_tick, status.resyncs,
            status.sent_rate / 1024.0, status.received_rate / 1024.0, status.again_rate);
        return true;
    }
    case HASH: {
        if (check) return true;
        purr_view_packet pkt;
        uint64_t hash;
        if (!snapshot(e, &pkt) || !purr_console_hash(e, &hash)) return false;
        say("Tick %u  %016llx", pkt.tick, (unsigned long long)hash);
        return true;
    }
    case CALC: {
        double value;
        const char *error = math_value(words + 1, n - 1, &value);
        if (error) { say("%s", error); return false; }
        if (!check) say("%.15g", value);
        return true;
    }
    case BINDS:
        dump(true);
        if (!used) say("No shortcuts. Try bind F6 network.");
        return true;
    case BIND:
    case UNBIND: {
        const int key = key_index(words[1]);
        if (key < 0) { say("Choose F1 through F12."); return false; }
        if (op == BIND) {
            if (openers >> key & 1) { say("%s opens the console. Choose another key.", keys[key]); return false; }
            const char *action = line->raw + line->offsets[2];
            if (strlen(action) >= BIND_SIZE || strpbrk(action, "\n\r")) {
                say("Keep a shortcut on one line under %d UTF-8 bytes.", BIND_SIZE);
                return false;
            }
            if (!execute(e, line, 2, true, save)) return false;
            strcpy(bindings[key], action);
            say("%s  %s", keys[key], action);
        } else {
            bindings[key][0] = 0;
            say("Unbound %s", keys[key]);
        }
        *save = true;
        return true;
    }
    case GAME: break;
    }
    bool ambiguous;
    const purr_view_named *cmd = lookup(name, &ambiguous);
    if (!cmd) {
        say("%s", ambiguous ? "Several commands match. Use the full name from help." :
                              "Unknown command. Type help to see dev commands.");
        return false;
    }
    if (op == HELP) { if (!check) signature(catalog, cmd); return true; }
    return send_line(e, cmd, n - 1, words + 1, check);
}

#include "console_editor.inc"
#endif
