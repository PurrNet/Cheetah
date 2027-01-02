// The package's PurrAnimator as the match's animator: a MonoBehaviour of
// PURR_ANIMATOR_GUID's script, saved as Unity's Animator saves its own (m_Controller, m_Avatar, m_ApplyRootMotion), is
// the Animator package's Animated on its object's entity, playing the controller the editor exported on that avatar.
//
// Two passes, as a MeshCollider's mesh (unity_meshes.inc): the bake lists each controller and avatar it meets in the
// meshes' wanted list (`<controller guid> <fileID> animator <avatar guid> <fileID>`), the editor exports what's missing
// or stale into ANIMATOR_EXPORTS and builds again, and the bake puts each export a build needs, once, into a source of
// the game's (UNITY_ANIMATORS_PATH). An export is what purr's baker reads of every engine (bake_animators.h):
// `<pair>.json` the controller, `<pair>.txt` what it was exported from and what of it does nothing here, `<clip>.json` each
// clip and `<clip>.clip` its samples. The rows, the names held to them and the events' system are the baker's.
//
// The game's C#, as its lowering says (the identities' facts): the names its code uses ("animator": a parameter, a
// state, a layer of a class's PurrAnimator), checked against the controller of every PurrAnimator on an object where
// the class is; and the structs a clip's event can be ("clipEvents"), which the source sends to the entity as the clip
// passes the event.
//
// Included by unity_assets.c after unity_meshes.inc, whose `meshes.required` it shares, and unity_physics.inc, whose
// helpers it uses.

#include "bake_animators.h"

#define ANIMATOR_EXPORTS "Library/Purr/animators/" // From the project's folder, and the declarations' own

enum { ANIMATOR_MISSING, ANIMATOR_UNREADABLE, ANIMATOR_READ };

// A clip on an avatar as the editor exported it
typedef struct anim_clip {
    char *name; // <clip guid>_<fileID>_<avatar guid>_<fileID>
    int state;
    bool stale;
    bool written; // A written animator plays it: declared once
    char *text;   // Its .json, which `is` is read from
    bake_clip *is;
} anim_clip;

typedef struct anim_curve anim_curve; // unity_clip_sets.inc

// A controller on an avatar as the editor exported it
typedef struct anim_pair {
    char controller[33], avatar[33];
    int64_t controller_id, avatar_id;
    char *name;
    int state;
    bool stale;
    bool written;
    char *text; // Its .json, which `is` is read from
    char *ignored; // Its .txt's lines of what the match makes nothing of (PurrAnimators.cs's Ignored), and its clips' curves...
    anim_curve *curves; // ...once clip_curves_read has read them
    int curve_count;
    int played_count; // ...of which the match plays this many things (unity_clip_match.inc)
    bake_controller *is; // Its bones by their paths from the avatar's root (Armature/Hips/Spine), parents first
    int *clips; // In animators.clips
    int clip_count;
} anim_pair;

// A name the game's code uses of a class's PurrAnimator (the facts' "animator")
typedef struct anim_name {
    char *class_name, *kind, *name, *type, *at;
    char *on; // Whose animator: NULL for the class's own object's, "under", "above", "field <name>" or "elsewhere"
    int layer;
    int line; // In `at`
    bool placed; // An object of the match has the class
    int *said; // The pairs it was said of, once each
    int said_count, said_capacity;
} anim_name;

static struct {
    project *p;
    anim_pair *pairs;
    int pair_count, pair_capacity;
    anim_clip *clips;
    int clip_count, clip_capacity;
    anim_name *names;
    int name_count, name_capacity;
    bake_events events; // The structs of the game's a clip's event can be (the facts' "clipEvents")
    baker baker;    // What writes the rows
    text heard;    // ...and the first of what it said is wrong with the export it was reading or writing
} animators;

static const map_component animator_component = {.name = (char *)"PurrAnimator"};

// ---------------------------------------------------------------------------
// The facts

static void clip_things_reset(void); // unity_clip_match.inc
static void clip_things_text(text *t);
static void clip_sizes_text(const project *p, text *t);

static void animators_reset(void)
{
    for (int i = 0; i < animators.name_count; i++) {
        anim_name *n = &animators.names[i];
        free(n->class_name), free(n->kind), free(n->name), free(n->type), free(n->at), free(n->on), free(n->said);
    }
    animators.name_count = 0;
    clip_things_reset();
    animators.events = (bake_events){0};
}

static char *animators_fact(const json *j, const char *key)
{
    const char *s = json_str(json_get(j, key));
    return s ? dup(s) : NULL;
}

// ...for the baker, which keeps what it's given in the compiler's memory
static str animators_told(const json *j, const char *key)
{
    const char *s = json_str(json_get(j, key));
    return str_from(str_to_cstr(str_from(s ? s : "")));
}

// One assembly's facts: after those of the assemblies before it
static void animators_facts_read(const json *facts)
{
    const json *names = json_get(facts, "animator");
    for (int i = 0; names && names->kind == JSON_ARRAY && i < names->count; i++) {
        const json *j = names->items[i];
        if (!json_str(json_get(j, "class")) || !json_str(json_get(j, "kind")) || !json_str(json_get(j, "name"))) continue;
        grow((void **)&animators.names, &animators.name_capacity, animators.name_count, sizeof *animators.names);
        anim_name *n = &animators.names[animators.name_count++];
        *n = (anim_name){animators_fact(j, "class"), animators_fact(j, "kind"), animators_fact(j, "name"),
                         animators_fact(j, "type"), animators_fact(j, "at"), animators_fact(j, "on"), json_int(json_get(j, "layer"), -1),
                         0, false, NULL, 0, 0};
        char *line = n->at ? strrchr(n->at, ':') : NULL; // Assets/Brawler.cs:12
        if (line) {
            *line++ = '\0';
            n->line = atoi(line);
        }
    }
    const json *events = json_get(facts, "clipEvents");
    for (int i = 0; events && events->kind == JSON_ARRAY && i < events->count; i++) {
        const json *j = events->items[i];
        if (!json_str(json_get(j, "function"))) continue;
        const bake_event event = {animators_told(j, "function"), animators_told(j, "type"), animators_told(j, "float"),
                                  animators_told(j, "int"), animators_told(j, "string"), animators_told(j, "refused")};
        vec_push(animators.events, event);
    }
}

// ---------------------------------------------------------------------------
// The baker

// What the baker says while it reads or writes an export: the first of it is said of what the export is of
static void anim_hear(void *user, const diag_severity severity, const loc at, const char *message)
{
    (void)user;
    (void)at;
    if (severity == DIAG_ERROR && !animators.heard.n) puts_(&animators.heard, message);
}

static void anim_listen(void)
{
    free(animators.heard.s);
    animators.heard = (text){0};
    animators.baker.failed = false;
    diag_set_sink(anim_hear, NULL);
}

// The one object of an export's text, or NULL for what isn't JSON
static const graph_json *anim_json(const char *path, const char *body)
{
    source *src = NEW(source);
    src->path = path;
    src->text = body;
    src->len = strlen(body);
    return graph_json_parse(src);
}

// ---------------------------------------------------------------------------
// The exports

static void clip_curves_free(anim_pair *x);                          // unity_clip_sets.inc
static void clip_looks_take(anim_pair *x, text *map, int *listed);

static void animators_begin(project *p)
{
    animators.p = p;
    for (int i = 0; i < animators.pair_count; i++) {
        anim_pair *x = &animators.pairs[i];
        clip_curves_free(x);
        free(x->name), free(x->text), free(x->ignored), free(x->clips);
    }
    animators.pair_count = 0;
    for (int i = 0; i < animators.clip_count; i++) {
        anim_clip *c = &animators.clips[i];
        free(c->name), free(c->text);
    }
    animators.clip_count = 0;
    animators.baker = (baker){.path = "", .host = DIAG_HOST_UNITY};
}

// The path of an export, from the project's folder
static char *animator_path(const char *name, const char *ending)
{
    text t = {0};
    put(&t, animators.p->assets, animators.p->project_length);
    putf(&t, ANIMATOR_EXPORTS "%s%s", name, ending);
    return t.s;
}

// Whether the asset of `guid`, or its .meta, was saved after `written`
static bool animator_newer(const char *guid, const int64_t written)
{
    const asset *a = asset_of_kind(animators.p, guid, META_ANIMATION);
    if (!a) return false;
    text meta = {0};
    putf(&meta, "%s.meta", a->path);
    const bool newer = disk_mtime(a->path) > written || disk_mtime(meta.s) > written;
    free(meta.s);
    return newer;
}

// A reference's ID as an export's name has it: a fileID below 0 as n and its digits
static void animator_id(text *t, const int64_t id)
{
    putf(t, "%s%lld", id < 0 ? "n" : "", (long long)(id < 0 ? -id : id));
}

static anim_clip *anim_clip_of(const char *name)
{
    for (int i = 0; i < animators.clip_count; i++) {
        if (strcmp(animators.clips[i].name, name) == 0) return &animators.clips[i];
    }
    grow((void **)&animators.clips, &animators.clip_capacity, animators.clip_count, sizeof *animators.clips);
    anim_clip *c = &animators.clips[animators.clip_count++];
    *c = (anim_clip){.name = dup(name), .state = ANIMATOR_MISSING};
    char *path = animator_path(name, ".json"), *samples = animator_path(name, ".clip");
    c->text = disk_read(path, NULL);
    if (c->text) {
        anim_listen();
        const graph_json *is = anim_json(path, c->text);
        c->is = is ? bake_clip_read(&animators.baker, is) : NULL;
        if (c->is && (!str_starts_with_c(c->is->name, "C_") || strcmp(str_to_cstr(c->is->name) + 2, name) != 0)) c->is = NULL;
        diag_set_sink(NULL, NULL);
        c->state = c->is && disk_exists(samples) ? ANIMATOR_READ : ANIMATOR_UNREADABLE;
        // Older than the clip's asset (an .anim, or the model it's in) or its import settings
        char guid[33] = {0};
        memcpy(guid, name, strlen(name) >= 32 ? 32 : strlen(name));
        c->stale = c->state == ANIMATOR_READ && animator_newer(guid, disk_mtime(path));
    }
    free(path);
    free(samples);
    return c;
}

// The base controller an AnimatorOverrideController overrides: its GUID into `guid`, "" for none
static void animator_base(const char *controller, char guid[33])
{
    guid[0] = '\0';
    const asset *a = asset_of_kind(animators.p, controller, META_ANIMATION);
    if (!a || !ends_with(a->path, ".overrideController")) return;
    char *body = disk_read(a->path, NULL);
    const char *at = body ? strstr(body, "\n  m_Controller: {") : NULL;
    const char *g = at ? strstr(at, "guid: ") : NULL;
    const char *close = at ? strchr(at, '}') : NULL;
    if (g && (!close || g < close)) {
        int n = 0;
        while (n < 32 && isxdigit((unsigned char)g[6 + n])) guid[n] = g[6 + n], n++;
        guid[n] = '\0';
    }
    free(body);
}

static anim_pair *anim_pair_of(const char *controller, const int64_t controller_id, const char *avatar, const int64_t avatar_id)
{
    for (int i = 0; i < animators.pair_count; i++) {
        anim_pair *x = &animators.pairs[i];
        if (x->controller_id == controller_id && x->avatar_id == avatar_id && strcmp(x->controller, controller) == 0
            && strcmp(x->avatar, avatar) == 0)
            return x;
    }
    grow((void **)&animators.pairs, &animators.pair_capacity, animators.pair_count, sizeof *animators.pairs);
    anim_pair *x = &animators.pairs[animators.pair_count++];
    *x = (anim_pair){.controller_id = controller_id, .avatar_id = avatar_id, .state = ANIMATOR_MISSING};
    snprintf(x->controller, sizeof x->controller, "%s", controller);
    snprintf(x->avatar, sizeof x->avatar, "%s", avatar);
    text name = {0};
    putf(&name, "%s_", controller);
    animator_id(&name, controller_id);
    putf(&name, "_%s_", avatar);
    animator_id(&name, avatar_id);
    x->name = name.s;
    char *row = animator_path(x->name, ".json"), *head = animator_path(x->name, ".txt");
    x->text = disk_read(row, NULL);
    char *said = disk_read(head, NULL);
    if (x->text || said) {
        // Of the version this reads (`PURRANIM 7 <dependency hash>`)
        if (x->text && said && strncmp(said, "PURRANIM 7 ", 11) == 0) {
            const char *in = strstr(said, "\nin ");
            x->ignored = in ? dup(in + 1) : NULL;
            anim_listen();
            const graph_json *is = anim_json(row, x->text);
            x->is = is ? bake_controller_read(&animators.baker, is, false) : NULL;
            if (x->is && (!str_starts_with_c(x->is->name, "K_") || strcmp(str_to_cstr(x->is->name) + 2, x->name) != 0)) x->is = NULL;
            diag_set_sink(NULL, NULL);
        }
        x->state = x->is ? ANIMATOR_READ : ANIMATOR_UNREADABLE;
        for (int i = 0; x->state == ANIMATOR_READ && i < x->is->clips.count; i++) {
            const str clip = x->is->clips.items[i];
            const anim_clip *c = anim_clip_of(str_to_cstr(clip) + (str_starts_with_c(clip, "C_") ? 2 : 0));
            x->clips = realloc(x->clips, sizeof *x->clips * (size_t)(x->clip_count + 1));
            if (!x->clips) abort();
            x->clips[x->clip_count++] = (int)(c - animators.clips);
            // A clip it plays that isn't exported is the controller's export missing: its row names it
            if (c->state != ANIMATOR_READ) x->state = c->state;
            x->stale = x->stale || c->stale;
        }
        // Older than the controller (the one an override overrides too), the avatar, or their import settings
        const int64_t written = disk_mtime(row);
        char base[33];
        animator_base(controller, base);
        x->stale = x->stale || animator_newer(controller, written) || animator_newer(avatar, written)
                   || (base[0] && animator_newer(base, written));
    }
    free(said);
    free(row);
    free(head);
    return x;
}

// ---------------------------------------------------------------------------
// Reading PurrAnimator

// The file's PurrAnimators, each into a slot of its object's: its controller, its avatar, root motion and whether
// it's on, by property path, as a prefab instance's changes name them
static void animator_read(struct expansion *x)
{
    const yaml_file *f = x->f;
    for (int i = 0; i < f->count; i++) {
        const yaml_document *d = &f->documents[i];
        if (d->stripped || d->class_id != UNITY_MONO_BEHAVIOUR) continue;
        char guid[33];
        yaml_reference(yaml_get(d->body, "m_Script"), guid);
        if (strcmp(guid, PURR_ANIMATOR_GUID) != 0) continue;
        char unused[33];
        node *n = node_of(x, yaml_reference(yaml_get(d->body, "m_GameObject"), unused));
        if (!n) continue;
        const int slot = owned_slot(n, &animator_component); // (which may move the object's slots)
        owned *o = &n->owned[slot];
        o->removed = false;
        static const char *const keys[] = {"m_Enabled", "m_Controller", "m_Avatar", "m_ApplyRootMotion"};
        for (size_t k = 0; k < sizeof keys / sizeof keys[0]; k++) flatten(o, keys[k], yaml_get(d->body, keys[k]));
        set_flat(o, PHYSICS_FROM, x->file->guid);
        add_id_indexed(x, n, x->file->guid, d->file_id, 3, &animator_component);
    }
}

// The object's PurrAnimator, where it has one
static const owned *animator_owned(const node *n)
{
    for (int i = 0; i < n->owned_count; i++) {
        if (n->owned[i].component == &animator_component && !n->owned[i].removed) return &n->owned[i];
    }
    return NULL;
}

// Why a PurrAnimator is left out, or ANIMATOR_CARRIED
typedef enum animator_reason {
    ANIMATOR_CARRIED,
    ANIMATOR_OFF,
    ANIMATOR_NO_CONTROLLER,
    ANIMATOR_CONTROLLER_IN_FILE,
    ANIMATOR_NO_AVATAR,
    ANIMATOR_AVATAR_IN_FILE,
    ANIMATOR_NOT_EXPORTED,
    ANIMATOR_BAD_EXPORT,
} animator_reason;

static bool animator_guid(const char *guid)
{
    return guid && strlen(guid) == 32 && strspn(guid, "0123456789abcdef") == 32;
}

static animator_reason animator_reason_of(const owned *o, anim_pair **found)
{
    *found = NULL;
    if (physics_number(o, "m_Enabled", 1) == 0) return ANIMATOR_OFF;
    const char *cid = get_flat(o, "m_Controller.fileID"), *cguid = get_flat(o, "m_Controller.guid");
    const char *aid = get_flat(o, "m_Avatar.fileID"), *aguid = get_flat(o, "m_Avatar.guid");
    const int64_t controller = cid ? strtoll(cid, NULL, 10) : 0, avatar = aid ? strtoll(aid, NULL, 10) : 0;
    if (controller == 0) return ANIMATOR_NO_CONTROLLER;
    if (!animator_guid(cguid)) return ANIMATOR_CONTROLLER_IN_FILE;
    if (avatar == 0) return ANIMATOR_NO_AVATAR;
    if (!animator_guid(aguid)) return ANIMATOR_AVATAR_IN_FILE;
    anim_pair *x = anim_pair_of(cguid, controller, aguid, avatar);
    *found = x;
    return x->state == ANIMATOR_MISSING ? ANIMATOR_NOT_EXPORTED : x->state == ANIMATOR_UNREADABLE ? ANIMATOR_BAD_EXPORT : ANIMATOR_CARRIED;
}

// An asset as an author knows it: its file, or its GUID where the project hasn't it
static void animator_named(const char *guid, text *out)
{
    const asset *a = asset_of_kind(animators.p, guid, META_ANIMATION);
    if (a) puts_(out, a->local);
    else putf(out, "%s, which isn't in the project's Assets", guid);
}

// ---------------------------------------------------------------------------
// The names the game's code uses, checked against the controller

// Whether the class `o` is of (or a class above it) is the one a name's facts name
static bool animator_class_is(const owned *o, const char *name)
{
    if (o->removed || !o->component->identity) return false;
    const map_component *c = o->component;
    return strcmp(c->name, name) == 0 || (c->class_name && strcmp(c->class_name, name) == 0);
}

// What is wrong with a name the code uses of the pair's controller, and the fix: false where it has it
static bool animator_name_problem(const anim_name *u, const anim_pair *x, sb *problem, sb *fix)
{
    const bake_use use = {str_from(u->kind), str_from(u->name), str_from(u->type ? u->type : ""), u->layer};
    return bake_controller_lacks(DIAG_HOST_UNITY, x->is, &use, problem, fix);
}

// The name held to the controller the PurrAnimator on `n` plays, said once of each controller
static void animator_check_name(const emitter *e, anim_name *u, const node *n, const anim_pair *x)
{
    const int pair = (int)(x - animators.pairs);
    for (int k = 0; k < u->said_count; k++) {
        if (u->said[k] == pair) return;
    }
    sb problem = {0}, fix = {0};
    if (animator_name_problem(u, x, &problem, &fix)) {
        grow((void **)&u->said, &u->said_capacity, u->said_count, sizeof *u->said);
        u->said[u->said_count++] = pair;
        char *object = object_said(e, n);
        text controller = {0};
        animator_named(x->controller, &controller);
        say_error_at(u->at ? u->at : e->file->local, u->line, 0, "%s %s (controller %s, PurrAnimator on %s in %s). %s",
                     u->class_name, problem.data, controller.s, object, e->file->local, fix.data);
        animators.p->failed = true;
        free(object);
        free(controller.s);
    }
}

// The first object with a PurrAnimator from `n` down, `n` first and each child with what is under it before the next, as
// GetComponentInChildren finds it
static const node *animator_under(const node *n)
{
    if (!in_match(n)) return NULL;
    if (animator_owned(n)) return n;
    for (int i = 0; i < n->child_count; i++) {
        const node *found = animator_under(n->children[i]);
        if (found) return found;
    }
    return NULL;
}

// The object whose PurrAnimator the code of `o`, a class on `n`, means by `on`: NULL where the scene doesn't say
static const node *animator_meant(const node *n, const owned *o, const char *on)
{
    if (!on) return n;
    if (strcmp(on, "under") == 0) return animator_under(n);
    if (strcmp(on, "above") == 0) {
        while (n && !animator_owned(n)) n = n->parent;
        return n;
    }
    if (strncmp(on, "field ", 6) != 0) return NULL;
    const map_component *c = o->component;
    for (int i = 0; i < c->field_count; i++) {
        if (strcmp(c->fields[i].key, on + 6) != 0) continue;
        const char *v = get_flat(o, c->fields[i].key);
        const long k = v && v[0] == '@' ? strtol(v + 1, NULL, 10) : -1;
        return k >= 0 && k < o->ref_count && o->refs[k].object ? o->refs[k].target : NULL;
    }
    return NULL;
}

// The names the code of the classes on `n` uses of PurrAnimators, each held to the controller of the one it means
static void animator_check_names(const emitter *e, const node *n)
{
    for (int i = 0; i < animators.name_count; i++) {
        anim_name *u = &animators.names[i];
        for (int k = 0; k < n->owned_count; k++) {
            if (!animator_class_is(&n->owned[k], u->class_name)) continue;
            u->placed = true;
            const node *of = animator_meant(n, &n->owned[k], u->on);
            const owned *o = of ? animator_owned(of) : NULL;
            anim_pair *x;
            if (o && animator_reason_of(o, &x) == ANIMATOR_CARRIED) animator_check_name(e, u, of, x);
            break;
        }
    }
}

// The names of animators only the running game knows ("elsewhere"): one that no controller the match plays has is in
// none it could be asked of
static void animators_check_elsewhere(void)
{
    int written = 0;
    for (int k = 0; k < animators.pair_count; k++) written += animators.pairs[k].written;
    for (int i = 0; written && i < animators.name_count; i++) {
        const anim_name *u = &animators.names[i];
        if (!u->placed || !u->on || strcmp(u->on, "elsewhere") != 0) continue;
        bool found = false;
        sb problem = {0}, fix = {0};
        // (of several controllers, the one that has the name as something else is the one to say)
        for (int k = 0; k < animators.pair_count && !found; k++) {
            if (!animators.pairs[k].written) continue;
            sb p = {0}, f = {0};
            found = !animator_name_problem(u, &animators.pairs[k], &p, &f);
            if (!found && (!problem.len || strstr(p.data, " as "))) problem = p, fix = f;
        }
        if (!found) {
            const bool another = written > 1 && !strstr(problem.data, " as ");
            if (another) {
                say_error_at(u->at, u->line, 0,
                             "%s uses the %s \"%s\", which none of the %d controllers the match's PurrAnimators play "
                             "has. Check the spelling, or add it in Unity's Animator window", u->class_name, u->kind,
                             u->name, written);
            } else {
                say_error_at(u->at, u->line, 0, "%s %s. %s", u->class_name, problem.data, fix.data);
            }
            animators.p->failed = true;
        }
    }
}

// ---------------------------------------------------------------------------
// Writing

// What's said of the object's PurrAnimator where the simulation leaves it out, with what to do, and of one it plays
// from an export older than what it was exported from
static void animator_unsaid(const emitter *e, const node *n, const owned *o, const animator_reason reason, const anim_pair *x)
{
    text what = {0}, why = {0};
    puts_(&what, "");
    puts_(&why, "");
    text controller = {0};
    puts_(&controller, "");
    if (x) animator_named(x->controller, &controller);
    switch (reason) {
    case ANIMATOR_CARRIED:
        if (x->stale) {
            putf(&what, "a PurrAnimator whose controller (%s), avatar or clips changed since they were exported", controller.s);
            puts_(&why, "so the match plays the old version. Build in the editor to update it");
        }
        break;
    case ANIMATOR_OFF:
        puts_(&what, "a PurrAnimator that is disabled in the Inspector");
        puts_(&why, "so it's left out of the simulation. Enable it to play it in the match");
        break;
    case ANIMATOR_NO_CONTROLLER:
        puts_(&what, "a PurrAnimator with no Controller");
        puts_(&why, "so it's left out of the simulation. Give it an Animator Controller or Animator Override Controller");
        break;
    case ANIMATOR_CONTROLLER_IN_FILE:
        puts_(&what, "a PurrAnimator whose controller is saved inside the scene or prefab");
        puts_(&why, "so it's left out of the simulation. Save the controller as its own asset");
        break;
    case ANIMATOR_NO_AVATAR:
        puts_(&what, "a PurrAnimator with no Avatar");
        puts_(&why, "so it's left out of the simulation. On the model's Rig tab choose Generic or Humanoid, Create From This Model and Apply. Assign the model's Avatar");
        break;
    case ANIMATOR_AVATAR_IN_FILE:
        puts_(&what, "a PurrAnimator whose avatar is saved inside the scene or prefab");
        puts_(&why, "so it's left out of the simulation. Assign the Avatar from a separate model asset (Rig > Generic or Humanoid > Create From This Model)");
        break;
    case ANIMATOR_NOT_EXPORTED:
    case ANIMATOR_BAD_EXPORT:
        if (meshes.required) {
            char *object = object_said(e, n);
            say_error_at(e->file->local, 0, 0,
                         "%s has a PurrAnimator whose controller (%s) %s. Build the game in the editor, then "
                         "build the player again (on a build server, first run the editor with -executeMethod "
                         "PurrNet.Cheetah.Editor.PurrBuild.Batch)", object, controller.s,
                    reason == ANIMATOR_NOT_EXPORTED ? "the editor hasn't exported" : "purr can't read as the editor exported it");
            free(object);
            animators.p->failed = true;
            break;
        }
        putf(&what, "a PurrAnimator whose controller (%s) %s", controller.s,
             reason == ANIMATOR_NOT_EXPORTED ? "the editor hasn't exported yet" : "purr can't read as the editor exported it");
        puts_(&why, "so it's left out of this build. Check the Avatar reference, especially after regenerating a model. "
                    "Fix any controller export warning in Unity and build in the editor");
        break;
    }
    // Give the editor the exact controller and the scripts on this object. It can still read clip Functions
    // when the Avatar is unusable, and can identify the warnings caused by this omission (PurrAnimators).
    if (reason == ANIMATOR_NO_AVATAR || reason == ANIMATOR_AVATAR_IN_FILE ||
        (!meshes.required && (reason == ANIMATOR_NOT_EXPORTED || reason == ANIMATOR_BAD_EXPORT))) {
        if (!x) animator_named(get_flat(o, "m_Controller.guid"), &controller);
        putf(&why, ". Omitted controller: %s", controller.s);
        for (int i = 0; i < n->owned_count; i++) {
            const owned *script = &n->owned[i];
            const map_component *c = script->component;
            if (!script->removed && c->identity) putf(&why, " | %s", c->class_name ? c->class_name : c->name);
        }
    }
    if (what.n) physics_warn(e, n, what.s, why.s);
    free(what.s);
    free(why.s);
    free(controller.s);
}

// Whether something scaled is above an animator's object, or may be once the match has it: where code gives an object a
// parent, sizes one, or spawns one at a scale of its own, and where a clip may. Its root motion then goes as Unity's does
// there (root_motion.purr's RootMovesApart)
static bool animator_under_scale(const emitter *e, const node *n)
{
    if (moves.parents) return true;
    for (const node *at = n->parent; at && !(e->scene && at == e->root); at = at->parent) {
        if (scales_set || moves.scales_any || at->scale[0] != 1 || at->scale[1] != 1 || at->scale[2] != 1 || animator_owned(at)) return true;
    }
    return false;
}

// The object's PurrAnimator as the Animator package's Animated, playing the controller exported on its avatar
static void animator_write(emitter *e, const node *n, const int depth)
{
    animator_check_names(e, n);
    const owned *o = animator_owned(n);
    if (!o) return;
    anim_pair *x;
    const animator_reason reason = animator_reason_of(o, &x);
    if (physics_said_here(e, o)) animator_unsaid(e, n, o, reason, x);
    if (reason != ANIMATOR_CARRIED) return;
    x->written = true;
    indent(&e->out, depth);
    putf(&e->out, "Animator.Animated { controller = Animator.Controller.K_%s, applyRootMotion = %s };\n", x->name,
         physics_number(o, "m_ApplyRootMotion", 0) != 0 ? "true" : "false");
    if (!animator_under_scale(e, n)) return;
    indent(&e->out, depth);
    puts_(&e->out, "Animator.RootMovesApart;\n");
}

// Whether the object's class needs Animator.Animated (its code reaches its PurrAnimator) and it hasn't one
static bool animator_lacks(const node *n, const char *need)
{
    if (strcmp(need, "Animator.Animated") != 0 && strcmp(need, "PurrAnimator") != 0) return false;
    return !animator_owned(n);
}

// What to do where a class whose code asks its own object for a PurrAnimator is on one that hasn't one: the model's,
// under it, is the usual one meant
static void animator_need_fix(const emitter *e, const node *n, const bool prefab, text *fix)
{
    const node *under = animator_under(n), *above = n->parent;
    while (above && !animator_owned(above)) above = above->parent;
    if (under || above) {
        char *where = object_said(e, under ? under : above);
        putf(fix, ". The one on %s is on another object. To use it, write `%s<PurrAnimator>()`, or keep it in a "
                  "`public PurrAnimator` field set in the Inspector", where, under ? "GetComponentInChildren" : "GetComponentInParent");
        free(where);
    } else {
        putf(fix, ". Add a PurrAnimator to it%s. If it's on another object, like the model, keep it in a `public PurrAnimator` "
                  "field set in the Inspector", prefab ? ", or open and save the prefab in Unity to add it" : "");
    }
}

// ---------------------------------------------------------------------------
// Colliders on bones

static char *joint_path(const emitter *e, const node *target); // unity_joints.inc
static void part_at_put(emitter *e, const char *what, text *values, int depth);

static void anim_mul(const double a[4], const double b[4], double out[4])
{
    const double q[4] = {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
                         a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
                         a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
                         a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
    memcpy(out, q, sizeof q);
}

// Where `n`'s object is on `body`'s, in the body's frame (as a shape's offset and rotation are)
static void anim_on_body(const node *n, const node *body, double at[3], double q[4])
{
    const physics_frame f = physics_frame_of(n), b = physics_frame_of(body);
    double back[4], from[3];
    conjugate(b.turn, back);
    for (int a = 0; a < 3; a++) from[a] = f.p[a] - b.p[a];
    rotate(back, from, at);
    anim_mul(back, f.turn, q);
    physics_unit(q);
}

static void anim_put_vector(text *t, const char *name, double v[3])
{
    for (int a = 0; a < 3; a++) v[a] = physics_clean((float)v[a]);
    if (v[0] != 0 || v[1] != 0 || v[2] != 0) physics_put_vector(t, name, v);
}

// The PurrAnimator above `n` whose bone `n` is on (`n`'s object, or the nearest above it under the animator's, by its
// path from the animator's), where the animator is carried: its object `*a`, its pair, the bone and the bone's object
static bool anim_bone_of(const node *n, const node **a, const owned **ao, anim_pair **x, int *bone, const node **b)
{
    *a = NULL;
    for (const node *at = n->parent; at && !*a; at = at->parent) {
        if ((*ao = animator_owned(at)) != NULL) *a = at;
    }
    if (!*a || animator_reason_of(*ao, x) != ANIMATOR_CARRIED) return false;
    *bone = -1;
    for (const node *at = n; at && at != *a && *bone < 0; at = at->parent) {
        const node *chain[512];
        int count = 0;
        for (const node *up = at; up && up != *a && count < 512; up = up->parent) chain[count++] = up;
        text path = {0};
        puts_(&path, "");
        for (int i = count - 1; i >= 0; i--) {
            if (path.n) puts_(&path, "/");
            puts_(&path, chain[i]->name);
        }
        for (int k = 0; k < (*x)->is->bones.count && *bone < 0; k++) {
            if (str_eq_c((*x)->is->bones.items[k], path.s)) *bone = k, *b = at;
        }
        free(path.s);
    }
    return *bone >= 0;
}

// Whether a collider of `n`'s follows a bone of a PurrAnimator's on `body`, the Rigidbody's above `n`: `n` is on a bone
// of a carried animator, and the body is the animator's object's or one above it
static bool anim_follows(const node *n, const node *body, const node **a, const owned **ao, anim_pair **x, int *bone,
                         const node **b)
{
    if (!body || !anim_bone_of(n, a, ao, x, bone, b)) return false;
    for (const node *at = *a; at; at = at->parent) {
        if (at == body) return true;
    }
    return false;
}

// Where a Convex MeshCollider of `n`'s on `body` (physics_body's) is cooked, where it follows a bone (anim_follows):
// `placed` (its place and turn on the body, mesh_placing_of's) made the bone's frame's, and `at` and `turn` the bone's
// place and turn on the body as the scene has it, its HullCollider's move there. False where it doesn't follow.
static bool animator_hull_frame(const node *n, const node *body, physics_placed *placed, double at[3], double turn[4])
{
    const node *a, *b;
    const owned *ao;
    anim_pair *x;
    int bone;
    if (!anim_follows(n, body, &a, &ao, &x, &bone, &b)) return false;
    double back[4], from[3], center[3], axis[4];
    anim_on_body(b, body, at, turn);
    conjugate(turn, back);
    for (int i = 0; i < 3; i++) from[i] = placed->offset[i] - at[i];
    rotate(back, from, center);
    anim_mul(back, placed->q, axis);
    physics_unit(axis);
    for (int i = 0; i < 3; i++) placed->offset[i] = center[i];
    for (int i = 0; i < 4; i++) placed->q[i] = axis[i];
    return true;
}

// A MeshCollider of `n`'s that isn't Convex, on `body` (physics_body's), where it would follow a bone (anim_follows): an
// error at the object, as a hitbox left behind its bone plays another game. True where it's said so
static bool animator_mesh_refused(const emitter *e, const node *n, const node *body)
{
    const node *a, *b;
    const owned *ao;
    anim_pair *x;
    int bone;
    if (!anim_follows(n, body, &a, &ao, &x, &bone, &b)) return false;
    char *object = object_said(e, n), *animator = object_said(e, a);
    say_error_at(e->file->local, 0, 0,
                 "%s has a MeshCollider that isn't Convex on the bone \"%s\" of the PurrAnimator on %s, so it "
                 "can't follow the bone. Turn on Convex, or use a BoxCollider, SphereCollider or CapsuleCollider",
                 object, str_to_cstr(x->is->bones.items[bone]), animator);
    free(object);
    free(animator);
    animators.p->failed = true;
    return true;
}

// The collider `o` of `n`'s, of `kind`, where `n` is a bone of the PurrAnimator's above it (or under one): its shape on
// `body` follows the bone's pose each tick (FollowBones*), from the place in the bone's frame the scene has it at.
// `others` are the kinds of the colliders the entity has besides, which stay where the scene puts them: said. A Convex
// MeshCollider's hull follows wherever the entity's other shape does, cooked in the bone's frame (mesh_placing_of).
static void animator_bone(emitter *e, const node *n, const owned *o, const physics_kind kind, const node *body,
                          const int depth, const char *others)
{
    const node *a = NULL, *b = NULL;
    const owned *ao = NULL;
    anim_pair *x;
    int bone;
    if (!anim_bone_of(n, &a, &ao, &x, &bone, &b)) return;
    const bool said = physics_said_here(e, o);
    char *animator = object_said(e, a);
    text what = {0}, why = {0};
    putf(&what, "a %s on the bone \"%s\" of the PurrAnimator on %s", o->component->name, str_to_cstr(x->is->bones.items[bone]), animator);
    puts_(&why, "");
    bool follows = false;
    bool above = false; // The body is the animator's object's, or one above it
    for (const node *at = a; at && body && !above; at = at->parent) above = at == body;
    // A Convex MeshCollider beside the entity's first collider follows with it (its hull, which the bake cooks in the
    // bone's frame where they follow): not one of the others that stay
    const char *mesh_key = physics_keys[PHYSICS_MESH];
    char *trimmed = NULL; // The others but the mesh
    const bool hull_beside = body && above && others && strstr(others, mesh_key);
    if (hull_beside) {
        text rest = {0};
        puts_(&rest, "");
        for (const char *at = others; *at;) {
            const char *end = strstr(at, " and ");
            const size_t n_at = end ? (size_t)(end - at) : strlen(at);
            if (!(n_at == strlen(mesh_key) && strncmp(at, mesh_key, n_at) == 0)) putf(&rest, "%s%.*s", rest.n ? " and " : "", (int)n_at, at);
            at += n_at + (end ? 5 : 0);
        }
        if (rest.n) trimmed = rest.s;
        else free(rest.s);
        others = trimmed;
    }
    if (kind != PHYSICS_BOX && kind != PHYSICS_SPHERE && kind != PHYSICS_CAPSULE && kind != PHYSICS_MESH) {
        puts_(&why, "which doesn't follow the bone. Use a BoxCollider, SphereCollider, CapsuleCollider or Convex "
                    "MeshCollider");
    } else if (!body) {
        // Its static body goes with the bone's Transform (scenery_on_bone)
    } else if (!above) {
        // Its body goes with the bone's Transform (body_at_bone), and it on the body where the bones between have it
        // (part_at): a dynamic one is where the physics puts it
        if (physics_number(physics_owned(body, PHYSICS_RIGIDBODY), "m_IsKinematic", 0) == 0)
            putf(&why, "which doesn't follow the bone because its PurrRigidbody (on %s) isn't kinematic, so physics moves it. Turn "
                       "on its Is Kinematic, or move the PurrRigidbody to the animator's object or one above it", body->name);
    } else {
        follows = true;
        if (others) {
            putf(&why, "which follows the bone, but the object's %s doesn't. Only the first collider on an object follows "
                       "a bone. Move the others to child objects of the bone", others);
        }
    }
    if (said && why.n) physics_warn(e, n, what.s, why.s);
    free(animator);
    free(what.s);
    free(why.s);
    free(trimmed);
    if (!follows) return;
    // The shape where the bake puts it on the body (physics_shape): its offset, its turn with a capsule's axis, and its
    // size there (a box's; a sphere's radius; a capsule's radius and height), which a bone's scale grows from. A
    // hull's (3) is none of these: it's cooked in the bone's frame, and moved where the bone is
    physics_placed placed = physics_place_on(n, o, body);
    int shape = kind == PHYSICS_BOX ? 0 : kind == PHYSICS_SPHERE ? 1 : kind == PHYSICS_CAPSULE ? 2 : 3;
    const physics_frame f = physics_frame_of(n);
    double s[3], size[3] = {0, 0, 0};
    physics_lossy(n, &f, s);
    for (int i = 0; i < 3; i++) s[i] = fabs(s[i]);
    if (shape == 0) {
        static const char *const axes[] = {"m_Size.x", "m_Size.y", "m_Size.z"};
        for (int i = 0; i < 3; i++) size[i] = fabs(physics_number(o, axes[i], 1)) * s[i];
    } else if (shape == 1) {
        size[0] = fabs(physics_number(o, "m_Radius", 0.5)) * fmax(s[0], fmax(s[1], s[2]));
    } else if (shape == 2) {
        const int axis = physics_axis(o);
        const double r = fabs(physics_number(o, "m_Radius", 0.5)) * fmax(s[(axis + 1) % 3], s[(axis + 2) % 3]);
        const double h = fabs(physics_number(o, "m_Height", 2)) * s[axis];
        size[0] = r;
        size[1] = h;
        if (h <= 2 * r && !codes_size(n)) shape = 1, size[1] = 0; // A Sphere, as physics_shape makes one no longer than it's wide
        else if (axis != 1) {
            const double h2 = sqrt(0.5);
            const double onto[4] = {axis == 2 ? h2 : 0, 0, axis == 0 ? -h2 : 0, h2};
            anim_mul(placed.q, onto, placed.q);
        }
    }
    // The animator's object on the body, its scale (the model's space to the world's), and the bone where the scene
    // has it on the body: the shape's center and turn in the bone's frame. And the bone's scale in the model where the
    // scene has it (its and its parents' under the animator's object, each axis by itself, as ModelPose has a pose's):
    // what the pose's scale grows the shape from
    double at[3], turn[4], bone_at[3], bone_turn[4], back[4], from[3], center[3], axis[4], scale[3], rest[3] = {1, 1, 1};
    for (const node *up = b; up && up != a; up = up->parent) {
        for (int i = 0; i < 3; i++) rest[i] *= up->scale[i];
    }
    for (int i = 0; i < 3; i++) rest[i] = physics_clean((float)rest[i]) == 0 ? 1 : rest[i]; // (none to grow from)
    anim_on_body(a, body, at, turn);
    anim_on_body(b, body, bone_at, bone_turn);
    const physics_frame fa = physics_frame_of(a);
    physics_lossy(a, &fa, scale);
    conjugate(bone_turn, back);
    for (int i = 0; i < 3; i++) from[i] = placed.offset[i] - bone_at[i];
    rotate(back, from, center);
    anim_mul(back, placed.q, axis);
    physics_unit(axis);
    char *path = joint_path(e, a);
    text values = {0};
    putf(&values, "animated = %s, bone = %d", path, bone);
    free(path);
    static const char *const shapes[] = {"Box", "Sphere", "Capsule", "Hull"}; // Animator.BoneShape's
    if (shape) putf(&values, ", shape = Animator.BoneShape.%s", shapes[shape]);
    anim_put_vector(&values, "at", at);
    physics_put_turn(&values, "turn", turn);
    if (scale[0] != 1 || scale[1] != 1 || scale[2] != 1) physics_put_vector(&values, "scale", scale);
    if (shape != 3) {
        anim_put_vector(&values, "center", center);
        if (shape != 1) physics_put_turn(&values, "axis", axis);
        physics_put_vector(&values, "size", size);
    }
    if (rest[0] != 1 || rest[1] != 1 || rest[2] != 1) physics_put_vector(&values, "rest", rest);
    indent(&e->out, depth);
    putf(&e->out, "Animator.OnBone { %s };\n", values.s);
    free(values.s);
    if (shape != 3 && codes_size(n)) {
        // Its own size and Center, which code sets, go to the shape's (partsSizedSource): where its object is in the
        // bone's frame, how it's turned there, and its scale
        double own_at[3], own_turn[4], own[3], own_axis[4];
        anim_on_body(n, body, own_at, own_turn);
        for (int i = 0; i < 3; i++) from[i] = own_at[i] - bone_at[i];
        rotate(back, from, own);
        anim_mul(back, own_turn, own_axis);
        physics_unit(own_axis);
        physics_lossy(n, &f, s);
        text sized = {0};
        puts_(&sized, "");
        anim_put_vector(&sized, "at", own);
        physics_put_turn(&sized, "turn", own_axis);
        if (s[0] != 1 || s[1] != 1 || s[2] != 1) physics_put_vector(&sized, "scale", s);
        part_at_put(e, "Box3D.OnBoneSized", &sized, depth);
    }
    if (!bone_goes(n)) return;
    // The animator's object may go on the body, or be sized (unity_moved.inc): what the shape was made with
    e->p->parts_moved_3d = true;
    text was = {0};
    puts_(&was, "");
    if (scale[0] != 1 || scale[1] != 1 || scale[2] != 1) physics_put_vector(&was, "scale", scale);
    if (rest[0] != 1 || rest[1] != 1 || rest[2] != 1) physics_put_vector(&was, "rest", rest);
    part_at_put(e, "Box3D.OnBoneAt", &was, depth);
}

// ---------------------------------------------------------------------------
// The end of a bake

// The animators' wanted lines, after the meshes' (a line `<controller guid> <fileID> animator <avatar guid> <fileID>`
// a pair)
static void animators_wanted(char **wanted)
{
    text t = {0};
    puts_(&t, *wanted ? *wanted : "");
    for (int i = 0; i < animators.pair_count; i++) {
        const anim_pair *x = &animators.pairs[i];
        putf(&t, "%s %lld animator %s %lld\n", x->controller, (long long)x->controller_id, x->avatar, (long long)x->avatar_id);
    }
    free(*wanted);
    *wanted = t.s;
}

// What's wrong with a clip's event, said at the clip
static void animators_say_event(void *user, const bake_clip *clip, const char *problem)
{
    (void)user;
    text where = {0};
    animator_named(str_to_cstr((str){clip->name.ptr + 2, 32}), &where); // C_<clip guid>_...
    say_error_at(where.s, 0, 0, "%s", problem);
    free(where.s);
    animators.p->failed = true;
}

// What a controller has that the match makes nothing of, each kind in one warning at its file, and once for each avatar
// it's played on
static void animator_ignored_said(const anim_pair *x)
{
    static const struct {
        const char *key, *what, *one, *more;
    } kinds[] = {
        {"writeDefaults ", "Write Defaults off in the state ", "does nothing in the match. Turn it on", "does nothing in the match. Turn it on"},
        {"ikPass ", "IK Pass on in the layer ", "does nothing in the match. Turn it off, and set IK goals in a [Simulate] method",
         "does nothing in the match. Turn it off, and set IK goals in a [Simulate] method"},
        {"additiveReference ", "an Additive Reference Pose on the clip ", "does nothing in the match. Make that pose the clip's first frame",
         "does nothing in the match. Make that pose each clip's first frame"},
        {"behaviour ", "the behaviour ", "never runs. Check the state in a [Simulate] method instead", "never run. Check the state in a [Simulate] method instead"},
    };
    if (!x->ignored || animators.p->quiet) return;
    for (const anim_pair *other = animators.pairs; other < x; other++) {
        if (other->written && other->ignored && strcmp(other->ignored, x->ignored) == 0) return;
    }
    const size_t file = strcspn(x->ignored, "\n"); // "in Assets/Fighter.controller"
    text at = {0};
    put(&at, x->ignored + 3, file - 3);
    const char *slash = strrchr(at.s, '/'), *name = slash ? slash + 1 : at.s;
    for (size_t i = 0; i < sizeof kinds / sizeof kinds[0]; i++) {
        const char *first = NULL;
        int count = 0;
        for (const char *line = x->ignored + file; *line; line += strcspn(line, "\n")) {
            line++; // (each ends with one)
            if (strncmp(line, kinds[i].key, strlen(kinds[i].key)) != 0) continue;
            if (!count++) first = line + strlen(kinds[i].key);
        }
        if (!count) continue;
        text more = {0};
        puts_(&more, "");
        if (count > 1) putf(&more, " and %d more", count - 1);
        say_warning_at(at.s, 0, 0, "%.*s has %s%.*s%s, which %s", (int)strcspn(name, "."), name, kinds[i].what, (int)strcspn(first, "\n"), first, more.s,
                       count > 1 ? kinds[i].more : kinds[i].one);
        free(more.s);
    }
    free(at.s);
}

// The exports the written animators play, each once, under UnityEngine.Animators, with the system that sends their
// clips' events: NULL for none. And each pair the bake met, for the editor to export (`wanted`, the meshes' list), and
// what each machine plays of them itself (`map`).
static char *animators_take(char **wanted, text *map)
{
    if (!meshes.p || !animators.p) return NULL;
    animators_wanted(wanted);
    baker *b = &animators.baker;
    int looks = 0;
    for (int i = 0; i < animators.pair_count; i++) {
        anim_pair *x = &animators.pairs[i];
        if (!x->written) continue;
        clip_looks_take(x, map, &looks);
        anim_listen();
        bake_controller_write(b, x->is);
        diag_set_sink(NULL, NULL);
        if (b->failed) {
            text controller = {0};
            animator_named(x->controller, &controller);
            say_error_at(controller.s, 0, 0, "%s", animators.heard.s);
            free(controller.s);
            animators.p->failed = true;
        }
        for (int k = 0; k < x->clip_count; k++) animators.clips[x->clips[k]].written = true;
        animator_ignored_said(x);
    }
    if (looks) puts_(map, "\n]");
    if (!b->out.len) return NULL;
    bake_clips clips = {0};
    const bake_controllers none = {0}; // (whose states send events)
    for (int i = 0; i < animators.clip_count; i++) {
        const anim_clip *c = &animators.clips[i];
        if (!c->written) continue;
        anim_listen();
        bake_clip_write(b, c->is, false);
        diag_set_sink(NULL, NULL);
        if (b->failed) animators_say_event(NULL, c->is, animators.heard.s);
        vec_push(clips, c->is);
    }
    animators_check_elsewhere();
    bake_events_write(b, &clips, &none, &animators.events, false, "SendClipEvents", animators_say_event, NULL);
    text t = {0};
    puts_(&t, "// The controllers and clips the project's PurrAnimators play, as the editor exported them\n"
              "namespace UnityEngine.Animators\n{\n");
    puts_(&t, b->out.data);
    clip_things_text(&t);
    puts_(&t, "}\n");
    clip_sizes_text(animators.p, &t);
    return t.s;
}
