// The match's settings of a Unity project, in the bake: Project Settings > PurrNet Cheetah > Match, which the editor
// saves as ProjectSettings/PurrCheetahMatch.asset (Editor/PurrMatchSettings.cs). Included by unity_assets.c.
//
// They are a `settings` block, a source of the game's named by that file (UNITY_MATCH_PATH), with each setting on the
// line the file has it on: what purrc says of a value is said at the line to change. A setting at its default isn't
// written, so a game that sets nothing there is the game it was, and one that sets a value there is the same as one
// that sets it in code.
//
// A game with `[assembly: Settings(...)]` has all its settings from it, and none from here: the page shows the
// attribute's values. What the page still holds is then said, as it does nothing.

#define MATCH_PAGE "Project Settings > PurrNet Cheetah > Match"

typedef enum match_kind { MATCH_INT, MATCH_FLOAT, MATCH_BOOL, MATCH_ENUM, MATCH_CLASS } match_kind;

// What an enum's values are, by number
static const char *const match_predictions[] = {"Prediction.Rollback", "Prediction.Delay", "Prediction.Owned", NULL};
static const char *const match_late_joiners[] = {"LateJoiners.Checked", "LateJoiners.AlwaysChecked", "LateJoiners.NeverChecked", NULL};

// Each as the editor saves it, which is as `settings` has it, with its default there and what the page calls it
static const struct match_setting {
    const char *key, *label;
    match_kind kind;
    double otherwise;
    const char *const *values; // An enum's
} match_settings[] = {
    {"maxPlayers", "Max players", MATCH_INT, 16},
    {"timeout", "Timeout", MATCH_INT, 5},
    {"lateJoiners", "Late joiners", MATCH_ENUM, 0, match_late_joiners},
    {"lateJoinLimit", "Late join limit", MATCH_INT, 20},
    {"hostMigration", "Host migration", MATCH_BOOL, 0},
    {"propagateOwnership", "Propagate ownership", MATCH_BOOL, 1},
    {"maxRewind", "Max rewind", MATCH_FLOAT, 0},
    {"prediction", "Prediction", MATCH_ENUM, 0, match_predictions},
    {"predictionRange", "Prediction range", MATCH_FLOAT, 0}, // 0: everything
    {"earlyInputs", "Early inputs", MATCH_BOOL, 1},
    {"authenticator", "Authenticator", MATCH_CLASS, 0},      // The editor's and the player's, which purr has no setting for
};

// A line of the file as `  key: value`: which setting it is, or NULL, and its value's text, ended there
static const struct match_setting *match_line(char *line, char **value)
{
    if (strncmp(line, "  ", 2) != 0) return NULL;
    for (size_t i = 0; i < sizeof match_settings / sizeof match_settings[0]; i++) {
        const size_t n = strlen(match_settings[i].key);
        if (strncmp(line + 2, match_settings[i].key, n) != 0 || line[2 + n] != ':') continue;
        *value = line + 2 + n + 1;
        while (**value == ' ') (*value)++;
        for (char *end = *value + strlen(*value); end > *value && (end[-1] == ' ' || end[-1] == '\r'); end--) end[-1] = '\0';
        return &match_settings[i];
    }
    return NULL;
}

// Whether a value is the setting's default, and its number where it is one
static bool match_default(const struct match_setting *s, const char *value, double *v, bool *numbered)
{
    char *end = NULL;
    *v = strtod(value, &end);
    *numbered = *value && !*end;
    if (s->kind == MATCH_CLASS) return !*value;
    return !*value || (*numbered && *v == s->otherwise);
}

// A setting as purrc reads it. What isn't one of its values is written as the file has it, for purrc to refuse there
static void match_value(text *t, const struct match_setting *s, const char *value, const double v, const bool numbered)
{
    putf(t, " %s = ", s->key);
    if (s->kind == MATCH_BOOL && numbered && (v == 0 || v == 1)) puts_(t, v == 1 ? "true" : "false");
    else if (s->kind == MATCH_ENUM && numbered && (v == 0 || v == 1 || v == 2)) puts_(t, s->values[(int)v]);
    else if (numbered) number(t, v);
    else puts_(t, value);
    puts_(t, ";");
}

// The source, or NULL for a project whose settings are all their defaults, or in code
static char *match_settings_source(project *p)
{
    char *body = physics_settings_text(p, UNITY_MATCH_FILE);
    if (!body) return NULL;
    // (the lowering writes a block for each attribute, one without fields too: Lowerer.Declarations.cs)
    const bool in_code = csharp_says(p, (const char *const[]){"\nsettings\n{", NULL});
    const settings_fault *fault = physics_settings_fault(body);
    if (fault) {
        if (!in_code) {
            say_error_at(UNITY_MATCH_PATH, 0, 0, "this file %s, so the build can't tell the match's settings (" MATCH_PAGE "). %s",
                         fault->what, fault->fix);
            p->failed = true;
        }
        free(body);
        return NULL;
    }
    // Prediction.Rollback's own settings are left out without it, as the page greys them out with the others, and so is
    // the limit of LateJoiners.Checked
    bool rollback = true, checked = true;
    text unused = {0}, out = {0};
    int count = 0;
    for (int pass = 0; pass < 2; pass++) {
        char *lines = dup(body);
        if (pass) puts_(&out, "settings {");
        for (char *line = lines; line;) {
            char *next = strchr(line, '\n');
            if (next) *next++ = '\0';
            char *value = NULL;
            const struct match_setting *s = match_line(line, &value);
            double v = 0;
            bool numbered = false;
            if (s && !match_default(s, value, &v, &numbered)) {
                if (!pass) {
                    if (s->values == match_predictions) rollback = false;
                    if (s->values == match_late_joiners) checked = false;
                    if (s->kind != MATCH_CLASS) count++;
                    putf(&unused, "%s%s", unused.n ? ", " : "", s->label);
                } else if (s->kind != MATCH_CLASS && (rollback || (strcmp(s->key, "predictionRange") != 0 && strcmp(s->key, "earlyInputs") != 0))
                           && (checked || strcmp(s->key, "lateJoinLimit") != 0)) {
                    match_value(&out, s, value, v, numbered);
                }
            }
            if (pass && next) puts_(&out, "\n");
            line = next;
        }
        free(lines);
        if (pass) puts_(&out, "}\n");
        if (in_code || !count) break;
    }
    if (in_code && unused.n) {
        say_warning_at(UNITY_MATCH_PATH, 0, 0, "%s in " MATCH_PAGE " %s nothing, because the game sets its settings in code. Set %s in "
                       "`[assembly: Settings(...)]`, or press Clear on that page", unused.s, strstr(unused.s, ", ") ? "do" : "does",
                       strstr(unused.s, ", ") ? "them" : "it");
    }
    free(unused.s);
    free(body);
    return out.s;
}
