// Session state shared by the hosts' text fields. A reload invalidates suggestions but keeps editing history.
static char *history[HISTORY];
static int entries, cursor;
static char draft[LINE_SIZE];
static struct {
    char seed[LINE_SIZE], inserted[LINE_SIZE];
    int index, count;
} cycle;

static void navigation_reset(void)
{
    cursor = entries;
    draft[0] = 0;
    cycle.count = 0;
}

static void reset(bool closing)
{
    purr_view_schema_free(catalog);
    catalog = NULL;
    if (closing) {
        clear_locals();
        for (int i = 0; i < entries; ++i) free(history[i]);
        entries = 0;
        memset(bindings, 0, sizeof bindings);
        openers = 0;
        purr_console_reset = NULL;
    }
    navigation_reset();
}

static void remember(const char *text)
{
    if (*text && (!entries || strcmp(history[entries - 1], text))) {
        char *copy = malloc(strlen(text) + 1);
        if (copy) {
            if (entries == HISTORY) {
                free(history[0]);
                memmove(history, history + 1, (HISTORY - 1) * sizeof *history);
                --entries;
            }
            history[entries++] = strcpy(copy, text);
        }
    }
    navigation_reset();
}

static const char *recall(const char *text, bool up)
{
    cycle.count = 0;
    if (cursor < entries && strcmp(text, history[cursor])) cursor = entries;
    if (cursor == entries) strcpy(draft, text);
    if (up && cursor) --cursor;
    if (!up && cursor < entries) ++cursor;
    return cursor == entries ? draft : history[cursor];
}

struct choices {
    const char *prefix;
    bool hint;
    int count, index;
    char pick[LINE_SIZE];
    const purr_view_named *candidate;
};

static bool offer(choices *c, const char *word)
{
    if (!matches(word, c->prefix, true)) return false;
    if (!c->hint && (c->index == c->count || c->index < 0))
        snprintf(c->pick, sizeof c->pick, "%s", word);
    ++c->count;
    return true;
}

static void command_choices(choices *c, bool binding)
{
    for (int i = 0; i < GAME; ++i) {
        if (binding && (i == BINDS || i == BIND || i == UNBIND)) continue;
        if (!offer(c, tools[i].name) || !c->hint) continue;
        if (used) say("\n");
        usage(i);
    }
    for (uint32_t i = 0; i < catalog->command_count + local_count; ++i) {
        const purr_view_named *cmd = command_at(i);
        if (!cmd->dev) continue;
        const char *alias = short_name(catalog, cmd);
        const char *word = matches(alias, c->prefix, true) ? alias : cmd->name;
        if (!offer(c, word)) continue;
        if (!c->hint && (c->index == c->count - 1 || c->index < 0)) c->candidate = cmd;
        if (c->hint) {
            if (used) say("\n");
            signature(catalog, cmd);
        }
    }
    if (c->hint && !c->count) say("No matching command. Type help to see all commands.");
}

static void suggest_value(choices *c, const char *word)
{
    if (offer(c, word) && c->hint) say("  %s", word);
}

static void field_choices(choices *c, const purr_view_field *f)
{
    if (c->hint) say("%s  %s", f->name, f->type_name);
    if (f->kind == PURR_VIEW_FIELD_BOOL) {
        suggest_value(c, "true");
        suggest_value(c, "false");
    } else if (f->kind == PURR_VIEW_FIELD_ENUM) {
        const purr_view_enum *en = enum_of(f);
        for (uint32_t k = 0; en && k < en->member_count; ++k) suggest_value(c, en->members[k].name);
    } else if (c->hint && f->kind == PURR_VIEW_FIELD_TEXT) say("  Quote text with spaces.");
    else if (c->hint && f->dim > 1) say("  %u values separated by commas", f->dim);
    if (c->hint && *c->prefix) {
        const char *error = argument(f, c->prefix, NULL, 0, false);
        if (error && !c->count) say("  %s", error);
        if (!error && f->dim == 1 && (f->kind == PURR_VIEW_FIELD_INT || f->kind == PURR_VIEW_FIELD_FLOAT ||
            f->kind == PURR_VIEW_FIELD_DOUBLE || f->kind == PURR_VIEW_FIELD_BYTE || f->kind == PURR_VIEW_FIELD_LONG)
            && strpbrk(c->prefix, "+-*/(")) {
            double result;
            if (!calculate(c->prefix, &result)) say("  = %.15g", result);
        }
    }
}

static void suggest(purr_embed *e, console_line *line, choices *c)
{
    char **words = line->words;
    int pos = line->count - 1;
    c->prefix = words[pos];
    if (line->quoted) {
        if (c->hint) say("Close the double quote. Use \\\" for a literal quote.");
        return;
    }
    if (!pos) { command_choices(c, false); return; }
    enum verb op = builtin(words[0]);
    if (op == BIND || op == UNBIND) {
        if (pos == 1) {
            if (c->hint) say("Shortcut");
            for (int i = 0; i < KEYS; ++i) {
                if (op == BIND ? !(openers >> i & 1) : *bindings[i] != 0) suggest_value(c, keys[i]);
            }
            if (c->hint && !c->count) say("  No matching shortcut.");
            return;
        }
        if (op == UNBIND || key_index(words[1]) < 0) { if (c->hint) usage(op); return; }
        words += 2;
        pos -= 2;
        if (!pos) { command_choices(c, true); return; }
        op = builtin(words[0]);
    }
    if (op == HELP && pos == 1) { command_choices(c, false); return; }
    if (op == CALC && c->hint) {
        double value;
        const char *error = math_value(words + 1, pos, &value);
        if (error) say("%s", *words[1] ? error : tools[CALC].description);
        else say("= %.15g", value);
        return;
    }
    if (op == INSPECT && pos == 1 && !c->hint) {
        target(e, NULL, NULL, NULL, c);
        return;
    }
    if (op != GAME) { if (c->hint) usage(op); return; }
    bool ambiguous;
    const purr_view_named *cmd = lookup(words[0], &ambiguous);
    if (!cmd) {
        if (c->hint) say("%s", ambiguous ? "Use the full command name shown in help." : "Unknown command. Type help.");
        return;
    }
    const purr_view_type *t = command_type(cmd);
    const uint32_t field = (uint32_t)pos - 1;
    if (c->hint) {
        signature(catalog, cmd);
        say("\n");
        for (uint32_t i = 0; i < field && i < t->field_count; ++i) {
            const char *error = argument(&t->fields[i], words[i + 1], NULL, i, false);
            if (error) { say("%s  %s", t->fields[i].name, error); return; }
        }
    }
    if (field < t->field_count) field_choices(c, &t->fields[field]);
    else if (field == t->field_count && cmd->target != -1) {
        if (c->hint) say("Optional target  @id    Tab cycles matching entities");
        else target(e, cmd, NULL, NULL, c);
    } else if (c->hint) {
        const bool targeted = cmd->target != -1 && field == t->field_count + 1 && words[field][0] == '@';
        say("%s", (field == t->field_count || targeted) && !*c->prefix ? "Enter to submit" : "Too many arguments.");
    }
}

static const char *complete(purr_embed *e, const char *text, uint32_t mode)
{
    const bool hint = mode == PURR_CONSOLE_HINT;
    const bool again = cycle.count > 1 && !strcmp(text, cycle.inserted);
    if (!again) cycle.count = 0;
    const bool back = mode == PURR_CONSOLE_PREVIOUS;
    const char *seed = !hint && again ? cycle.seed : text;
    console_line line;
    if (!tokenize(&line, seed, true)) return hint ? "Too many arguments." : "";
    choices c = {.hint = hint, .index = back ? -1 : 0};
    if (again) c.index = (cycle.index + (back ? -1 : 1) + cycle.count) % cycle.count;
    suggest(e, &line, &c);
    if (hint) return reply;
    if (!*c.pick) { cycle.count = 0; return ""; }
    // Only the selected name needs a collision check, even for an empty prefix.
    const char *word = c.pick;
    bool ambiguous;
    if (c.candidate && (builtin(word) != GAME || lookup(word, &ambiguous) != c.candidate)) word = c.candidate->name;
    const size_t start = (size_t)line.offsets[line.count - 1], len = strlen(word);
    if (start + len + 2 > LINE_SIZE) return "";
    if (!again) strcpy(cycle.seed, text);
    memcpy(cycle.inserted, seed, start);
    memcpy(cycle.inserted + start, word, len);
    strcpy(cycle.inserted + start + len, " ");
    cycle.index = c.index < 0 ? c.count - 1 : c.index;
    cycle.count = c.count;
    return cycle.inserted;
}

const char *purr_embed_console(purr_embed *e, const char *text, uint32_t mode)
{
    if (!text || strlen(text) >= LINE_SIZE)
        return mode == PURR_CONSOLE_SUBMIT ? "!Keep a line under 4096 UTF-8 bytes." :
               mode == PURR_CONSOLE_RUN || mode == PURR_CONSOLE_LOCAL ? "Keep a line under 4096 UTF-8 bytes." : "";
    uint32_t size = 0;
    const char *json = purr_embed_schema(e, &size);
    if (!json) return mode == PURR_CONSOLE_SUBMIT ? "!The game is not loaded." : "";
    used = 0;
    reply[0] = 0;
    purr_console_reset = reset;
    if (mode == PURR_CONSOLE_LOCAL) { cycle.count = 0; return register_local(text); }
    if (mode == PURR_CONSOLE_CLEAR_LOCALS) { cycle.count = 0; clear_locals(); return ""; }
    if (mode == PURR_CONSOLE_LOCAL_OK) { remember(text); return ""; }
    if (mode == PURR_CONSOLE_RESTORE) { restore(strcpy(reply, text)); return ""; }
    if (mode == PURR_CONSOLE_DUMP) { dump(false); return reply; }
    if (mode == PURR_CONSOLE_KEYS) { cycle.count = 0; opens(text); return ""; }
    if (mode == PURR_CONSOLE_OPEN) { navigation_reset(); return ""; }
    if (mode == PURR_CONSOLE_UP || mode == PURR_CONSOLE_DOWN) return recall(text, mode == PURR_CONSOLE_UP);
    if (mode == PURR_CONSOLE_SHORTCUT) {
        const int key = key_index(text);
        if (key < 0 || openers >> key & 1 || !*bindings[key]) return "";
        text = bindings[key];
    }
    if (!catalog) catalog = purr_view_schema_parse(json, size, NULL, 0);
    if (!catalog) return mode == PURR_CONSOLE_SUBMIT ? "!The game schema is unavailable." : "";
    if (mode >= PURR_CONSOLE_HINT && mode <= PURR_CONSOLE_PREVIOUS) return complete(e, text, mode);
    const bool submit = mode == PURR_CONSOLE_SUBMIT;
    if (!submit && mode != PURR_CONSOLE_RUN && mode != PURR_CONSOLE_SHORTCUT) return "";
    console_line line;
    if (!tokenize(&line, text, false) || line.quoted)
        return submit ? "!Close quotes and use at most 64 arguments." : "Close quotes and use at most 64 arguments.";
    if (mode == PURR_CONSOLE_SHORTCUT && line.count && builtin(line.words[0]) >= BIND && builtin(line.words[0]) <= UNBIND)
        return "Choose a game command or a read-only tool for this shortcut.";
    bool save = false;
    const bool ok = execute(e, &line, 0, false, &save);
    if (ok && reply[0] == '~') return reply;
    if (submit) {
        if (ok) remember(text);
        else cycle.count = 0;
        size_t n = strlen(reply);
        if (n + 1 == sizeof reply) {
            do { --n; } while ((reply[n] & 0xc0) == 0x80);
            reply[n] = 0;
        }
        memmove(reply + 1, reply, n + 1);
        reply[0] = ok ? (save ? '=' : '+') : '!';
    }
    return reply;
}
