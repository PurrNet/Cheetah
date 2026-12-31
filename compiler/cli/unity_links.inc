// Unity's links from one NavMesh to another, as packages/navigation's: where the match walks a NavMesh, or its code turns a link
// (the identities' facts, "navigation_links"), a NavMeshLink of the AI Navigation package on an object, scenery too, is a
// Navigation.Link of its entity, and so is Unity's old OffMeshLink. An object may have any number of them: past the first in the
// Inspector each is an entity of its own under the object's, as a second collider is (physics_part_begin), that has its place.
//
// Unity's rules of a link that the package has settings for: one agent goes over it at a time; its ends aren't scaled with its
// object; a point joins ground as far to the side as its agent type is wide and as far up or down as that steps, and one with a
// width only what's under its ends; and it's one area's, by which an agent may take it and by which it costs, or it has a cost.
//
// Included by unity_assets.c after unity_navmeshes.inc.

static const char *const link_names[2] = {"NavMeshLink", "OffMeshLink"};

typedef struct link_slots {
    map_component **all; // An object's first, second...: each a component of its own here
    int count, capacity;
} link_slots;

static link_slots link_kinds[2];

// A NavMesh of a scene, where it is, and a link of a scene: whether each end of that is near one is looked at once all are read
typedef struct link_ground {
    int asset, item; // Its scene, and which of the exports it is
    double pos[3], rot[4];
} link_ground;

typedef struct link_placed {
    int asset;
    char *said, *local, *called; // Its object, its file, and what it is
    int64_t agent;
    double at[2][3], aside[3]; // Its ends in the scene, and from its middle to the end of its width
    bool moves[2];
} link_placed;

static struct {
    link_ground *grounds;
    int ground_count, ground_capacity;
    link_placed *all;
    int count, capacity;
    int64_t *loose; // The agent types with a NavMesh that may be anywhere: a prefab's, or one that moves
    int loose_count, loose_capacity;
} links;

static void links_begin(void)
{
    for (int i = 0; i < links.count; i++) free(links.all[i].said), free(links.all[i].local);
    links.count = links.ground_count = links.loose_count = 0;
}

// 0 for a NavMeshLink, 1 for an OffMeshLink, and -1 for any other component
static int link_kind(const map_component *c)
{
    for (int k = 0; k < 2; k++) {
        if (c->name == link_names[k]) return k;
    }
    return -1;
}

static bool link_component(const map_component *c) { return link_kind(c) >= 0; }

static const char *link_key(const int old, const bool end) { return old ? end ? "m_End" : "m_Start" : end ? "m_EndTransform" : "m_StartTransform"; }

static bool link_refers(const map_component *c, const char *path)
{
    const int k = link_kind(c);
    return k >= 0 && (strcmp(path, link_key(k, false)) == 0 || strcmp(path, link_key(k, true)) == 0);
}

static const map_component *link_slot(const int kind, const int index)
{
    link_slots *s = &link_kinds[kind];
    while (s->count <= index) {
        grow((void **)&s->all, &s->capacity, s->count, sizeof *s->all);
        map_component *c = grab(sizeof *c);
        c->name = (char *)link_names[kind];
        s->all[s->count++] = c;
    }
    return s->all[index];
}

// A document of a file that is a link, into a slot of its object's: what Unity serialized of it, by property path. False for any other
static bool link_read(struct expansion *x, const yaml_document *d, const int at)
{
    if (!links_asked || d->stripped) return false;
    int kind = d->class_id == UNITY_OFF_MESH_LINK ? 1 : -1;
    char guid[33];
    if (d->class_id == UNITY_MONO_BEHAVIOUR) {
        yaml_reference(yaml_get(d->body, "m_Script"), guid);
        if (strcmp(guid, NAVMESH_LINK_GUID) == 0) kind = 0;
    }
    if (kind < 0) return false;
    const int64_t object = yaml_reference(yaml_get(d->body, "m_GameObject"), guid);
    node *n = node_of(x, object);
    if (!n) return true;
    int index = 0;
    for (int k = 0; k < n->owned_count; k++) index += link_kind(n->owned[k].component) == kind;
    const map_component *c = link_slot(kind, index);
    const int slot = owned_slot(n, c); // (which may move the object's slots)
    owned *o = &n->owned[slot];
    o->removed = false;
    static const char *const keys[] = {
        "m_Enabled", "m_SerializedVersion", "m_AgentTypeID", "m_StartPoint", "m_EndPoint", "m_Activated", "m_Width", "m_CostModifier", "m_IsOverridingCost",
        "m_Bidirectional", "m_AutoUpdatePosition", "m_Area", "m_CostOverride", "m_BiDirectional", "m_AutoUpdatePositions", "m_AreaIndex",
    };
    for (size_t k = 0; k < sizeof keys / sizeof keys[0]; k++) flatten(o, keys[k], yaml_get(d->body, keys[k]));
    set_flat(o, PHYSICS_FROM, x->file->guid);
    // Its place in the Inspector: one added to an instance's object after the prefab's own (physics_read)
    const int listed = physics_place(document(x->f, object), d->file_id);
    char place[32];
    snprintf(place, sizeof place, "%d", listed >= 0 ? listed : 1000000 + at);
    set_flat(o, PHYSICS_PLACE, place);
    for (int end = 0; end < 2; end++) component_reference(x, n, slot, link_key(kind, end), yaml_get(d->body, link_key(kind, end)));
    add_id_indexed(x, n, x->file->guid, d->file_id, 3, c);
    return true;
}

// The object an end is at, in place of a point: NULL for none, and for its own, which a file of a version before 2 has for none
static const reference *link_end(const node *n, const owned *o, const bool end)
{
    const int kind = link_kind(o->component);
    const reference *r = listeners_reference(o, get_flat(o, link_key(kind, end)));
    if (!r || !r->object || (!kind && r->target == n && physics_number(o, "m_SerializedVersion", 0) < 1)) return NULL;
    return r;
}

// Whether nobody goes over it as it was saved: it's off, or an old one that lacks an end, which Unity joins to nothing
static bool link_off(const node *n, const owned *o)
{
    if (physics_number(o, "m_Enabled", 1) == 0 || physics_number(o, "m_Activated", 1) == 0) return true;
    return link_kind(o->component) == 1 && (!link_end(n, o, false) || !link_end(n, o, true));
}

// The object's links of the match in the Inspector's order, into `out` (freed by the caller): how many. None that's off where no code
// turns one on
static int links_of(const node *n, const owned ***out)
{
    *out = NULL;
    int count = 0, capacity = 0;
    for (int i = 0; links_asked && i < n->owned_count; i++) {
        const owned *o = &n->owned[i];
        if (o->removed || !link_component(o->component) || (!links_turned && link_off(n, o))) continue;
        grow((void **)out, &capacity, count, sizeof **out);
        int at = count++;
        const double place = physics_number(o, PHYSICS_PLACE, 0);
        while (at > 0 && physics_number((*out)[at - 1], PHYSICS_PLACE, 0) > place) {
            (*out)[at] = (*out)[at - 1];
            at--;
        }
        (*out)[at] = o;
    }
    return count;
}

static const owned *link_first(const node *n)
{
    const owned **all;
    const owned *first = links_of(n, &all) ? all[0] : NULL;
    free((void *)all);
    return first;
}

static bool link_entity(const node *n) { return links_asked && link_first(n) && !navigation_adrift(n); }

static void links_referenced(const node *n, const owned *o)
{
    if (o->removed || !links_asked || (!links_turned && link_off(n, o))) return;
    for (int end = 0; end < 2; end++) referenced_set(link_end(n, o, end), false);
}

// The name of the entity one of the object's links is, where it's past the first
static void link_part_name(const node *n, const owned *const *all, const int at, char *name, const size_t size)
{
    int place = 1;
    for (int i = 0; i < at; i++) place += link_kind(all[i]->component) == link_kind(all[at]->component);
    part_name(n, all[at]->component->name, place, 0, name, size);
}

// The value of a field set to the link `part` of the object `n`, where that isn't the object's entity: false then, and for any other
static bool put_link(const emitter *e, const node *n, const map_component *part, text *t)
{
    if (!part || !link_component(part) || !n || (!n->emitted && n != e->root)) return false;
    const owned **all;
    const int count = link_entity(n) ? links_of(n, &all) : (all = NULL, 0);
    int at = 0;
    while (at < count && all[at]->component != part) at++;
    if (at > 0 && at < count) {
        char name[96];
        link_part_name(n, all, at, name, sizeof name);
        char *path = path_to(e, n);
        putf(t, "%s%s%s", path ? path : "", path ? "." : "", name);
        free(path);
    }
    free((void *)all);
    if (at == count) puts_(t, "default"); // Not the match's
    return at > 0;
}

// ---------------------------------------------------------------------------
// Writing

static double link_cost(const owned *o)
{
    if (link_kind(o->component) == 1) return physics_number(o, "m_CostOverride", -1);
    const double cost = physics_number(o, "m_CostModifier", -1);
    if (physics_number(o, "m_SerializedVersion", 0) < 1) return cost;
    return physics_number(o, "m_IsOverridingCost", 0) != 0 ? cost : -1;
}

static void link_point(const owned *o, const bool end, double p[3])
{
    static const char *const axes[] = {"x", "y", "z"};
    for (int a = 0; a < 3; a++) {
        char path[32];
        snprintf(path, sizeof path, "%s.%s", end ? "m_EndPoint" : "m_StartPoint", axes[a]);
        p[a] = physics_number(o, path, a < 2 ? 0 : end ? 2.5 : -2.5);
    }
}

static const navmesh_agent *link_agent(const owned *o)
{
    navmeshes_settings();
    const char *id = get_flat(o, "m_AgentTypeID");
    for (int i = 0; i < navmeshes.agent_count; i++) {
        if (navmeshes.agents[i].id == (id ? strtoll(id, NULL, 10) : 0)) return &navmeshes.agents[i];
    }
    return NULL;
}

// One in a scene, for its ends to be held to the NavMeshes there (links_lost). Not one that code may place
static void link_keep(const emitter *e, const node *n, const owned *o, const navmesh_agent *agent, const double width)
{
    const reference *ends[2] = {link_end(n, o, false), link_end(n, o, true)};
    const bool moves = scenery_moves(n) || (links_turned && (n->referenced || entity_besides(n)));
    link_placed l = {.asset = e->asset, .agent = agent->id, .called = o->component->name};
    const physics_frame f = physics_frame_of(n);
    const double *q = f.turn;
    double turn[3][3], ends_at[2][3];
    physics_rotation_matrix(q, turn);
    for (int end = 0; end < 2; end++) {
        l.moves[end] = ends[end] ? !ends[end]->target || scenery_moves(ends[end]->target) : moves;
        link_point(o, end, ends_at[end]);
        for (int a = 0; a < 3; a++) {
            l.at[end][a] = f.p[a] + turn[a][0] * ends_at[end][0] + turn[a][1] * ends_at[end][1] + turn[a][2] * ends_at[end][2];
        }
        if (ends[end] && ends[end]->target) {
            const physics_frame at = physics_frame_of(ends[end]->target);
            memcpy(l.at[end], at.p, sizeof at.p);
        }
    }
    const double x = l.at[1][0] - l.at[0][0], z = l.at[1][2] - l.at[0][2], length = sqrt(x * x + z * z);
    if (width > 0 && length > 1e-6) l.aside[0] = z / length * width / 2, l.aside[2] = -x / length * width / 2;
    else if (width > 0) l.aside[0] = width / 2;
    l.said = object_said(e, n);
    l.local = dup(e->file->local);
    grow((void **)&links.all, &links.capacity, links.count, sizeof *links.all);
    links.all[links.count++] = l;
}

// One as the package's Link: what isn't what that starts as. `of`: it's an entity of its own under that object's
static void link_put(emitter *e, const node *n, const owned *o, const node *of, const int depth)
{
    const bool old = link_kind(o->component) == 1;
    const navmesh_agent *agent = link_agent(o);
    if (!agent && physics_said_here(e, o)) {
        char what[96];
        snprintf(what, sizeof what, "a%s %s", old ? "n" : "", o->component->name);
        physics_warn(e, n, what, "whose agent type isn't in the Navigation window any more, so no simulated agent crosses it. Pick another Agent Type in its Inspector");
    }
    const double width = physics_number(o, "m_Width", 0), cost = link_cost(o);
    const int area = (int)physics_number(o, old ? "m_AreaIndex" : "m_Area", 0) & 31;
    text values = {0};
    puts_(&values, "");
    if (physics_number(o, "m_Enabled", 1) == 0) puts_(&values, "enabled = false");
    if (physics_number(o, "m_Activated", 1) == 0) putf(&values, "%sclosed = true", values.n ? ", " : "");
    for (int end = 0; end < 2; end++) {
        const reference *r = link_end(n, o, end);
        if (r) {
            char *object = object_said(e, n);
            text who = {0};
            putf(&who, "The %s of %s's %s", end ? "end" : "start", object, o->component->name);
            putf(&values, "%s%s = ", values.n ? ", " : "", end ? "endOf" : "startOf");
            put_reference(e, of ? NULL : n, r, 0, who.s, &values);
            free(object);
            free(who.s);
            continue;
        }
        double p[3];
        link_point(o, end, p);
        if (!old && (p[0] != 0 || p[1] != 0 || p[2] != 0)) physics_put_vector(&values, end ? "end" : "start", p);
    }
    if (width != 0) physics_put(&values, "width", width);
    if (physics_number(o, old ? "m_BiDirectional" : "m_Bidirectional", 1) == 0) putf(&values, "%sbothWays = false", values.n ? ", " : "");
    putf(&values, "%severyAgent = false", values.n ? ", " : "");
    if (agent && agent != navmeshes.agents) {
        puts_(&values, ", agent = ");
        put_json(&values, agent->name);
    }
    puts_(&values, ", mask = ");
    navmesh_put_mask(&values, agent ? (int)(1u << area) : 0);
    if (cost < 0) putf(&values, ", area = %d", area);
    else if (cost != 1) physics_put(&values, "cost", cost);
    putf(&values, ", reach = %d, rise = -1, single = true, sized = false", width > 0 ? 0 : -1);
    if (physics_number(o, old ? "m_AutoUpdatePositions" : "m_AutoUpdatePosition", 0) == 0) puts_(&values, ", follows = false");
    indent(&e->out, depth);
    putf(&e->out, "Navigation.Link { info = Navigation.LinkInfo { %s }", values.s);
    if (of) {
        char *path = path_to(e, of);
        putf(&e->out, ", of = %s", path ? path : "this.root");
        free(path);
    }
    puts_(&e->out, " };\n");
    free(values.s);
    navmeshes.links = true;
    if (e->scene && agent && !link_off(n, o)) link_keep(e, n, o, agent, width);
}

// The object's links: the first is its entity's, and each other an entity under that
static bool links_write(emitter *e, node *n, const int depth)
{
    if (!link_entity(n) || has_component(n, LINK_NEED)) return false;
    const owned **all;
    const int count = links_of(n, &all);
    link_put(e, n, all[0], NULL, depth);
    for (int i = 1; i < count; i++) {
        char name[96], buffer[32];
        link_part_name(n, all, i, name, sizeof name);
        indent(&e->out, depth);
        putf(&e->out, "entity %s // %s's %s link\n", name, n->name, physics_ordinal(i + 1, buffer, sizeof buffer));
        indent(&e->out, depth);
        puts_(&e->out, "{\n");
        indent(&e->out, depth + 1);
        puts_(&e->out, "offered Transform { localPosition = float3(0, 0, 0), localRotation = quaternion(0, 0, 0, 1), localScale = float3(1, 1, 1) };\n");
        link_put(e, n, all[i], n, depth + 1);
        indent(&e->out, depth);
        puts_(&e->out, "}\n");
    }
    free((void *)all);
    return true;
}

// ---------------------------------------------------------------------------
// The ends that join no NavMesh

static void links_ground(const emitter *e, const node *n, const navmesh_export *x)
{
    if (!links_asked) return;
    if (!e->scene || (n && scenery_moves(n))) {
        grow((void **)&links.loose, &links.loose_capacity, links.loose_count, sizeof *links.loose);
        links.loose[links.loose_count++] = x->agent;
        return;
    }
    grow((void **)&links.grounds, &links.ground_capacity, links.ground_count, sizeof *links.grounds);
    link_ground *g = &links.grounds[links.ground_count++];
    *g = (link_ground){.asset = e->asset, .item = (int)(x - navmeshes.items)};
    if (n) {
        const physics_frame f = physics_frame_of(n);
        memcpy(g->pos, f.p, sizeof f.p);
        memcpy(g->rot, f.turn, sizeof f.turn);
    } else {
        memcpy(g->pos, x->position, sizeof g->pos);
        memcpy(g->rot, x->rotation, sizeof g->rot);
    }
}

// How far a point is from the triangle `t`, seen from above, and how far above it: the ground there is beside it by the one and below
// it by the other
static void link_from(const double t[3][3], const double p[3], double *beside, double *above)
{
    const double x = p[0], z = p[2];
    const double ax = t[1][0] - t[0][0], az = t[1][2] - t[0][2], bx = t[2][0] - t[0][0], bz = t[2][2] - t[0][2];
    const double size = ax * bz - az * bx, px = x - t[0][0], pz = z - t[0][2];
    if (fabs(size) > 1e-12) {
        const double u = (px * bz - pz * bx) / size, v = (ax * pz - az * px) / size;
        if (u >= 0 && v >= 0 && u + v <= 1) {
            *beside = 0;
            *above = p[1] - (t[0][1] + u * (t[1][1] - t[0][1]) + v * (t[2][1] - t[0][1]));
            return;
        }
    }
    *beside = 1e30;
    for (int i = 0; i < 3; i++) {
        const double *from = t[i], *to = t[(i + 1) % 3];
        const double ex = to[0] - from[0], ez = to[2] - from[2], length = ex * ex + ez * ez;
        const double k = length > 0 ? fmax(0, fmin(1, ((x - from[0]) * ex + (z - from[2]) * ez) / length)) : 0;
        const double gap = hypot(x - from[0] - k * ex, z - from[2] - k * ez);
        if (gap >= *beside) continue;
        *beside = gap;
        *above = p[1] - (from[1] + k * (to[1] - from[1]));
    }
}

// Where along a wide end (-1 to 1) it may come nearest to a triangle: both its ends, across from the triangle's corners, where it goes
// over its edges, and some between for ground that slopes. A narrow one is a point. Says how many
enum { LINK_ALONG = 25 };
static int link_along(const link_placed *l, const int end, const double t[3][3], double along[LINK_ALONG])
{
    const double *at = l->at[end], x = l->aside[0], z = l->aside[2], size = x * x + z * z;
    if (size == 0) return along[0] = 0, 1;
    int n = 0;
    for (int s = -8; s <= 8; s++) along[n++] = s / 8.0;
    for (int i = 0; i < 3; i++) {
        const double *from = t[i], *to = t[(i + 1) % 3];
        const double ex = to[0] - from[0], ez = to[2] - from[2], fx = from[0] - at[0], fz = from[2] - at[2], turn = x * ez - z * ex;
        along[n++] = fmax(-1, fmin(1, (fx * x + fz * z) / size));
        if (fabs(turn) > 1e-12) along[n++] = fmax(-1, fmin(1, (fx * ez - fz * ex) / turn));
    }
    return n;
}

// How an end lies to the NavMesh of its scene that's nearest to joining it: false where none is there for its agent type
static bool link_nearest(const link_placed *l, const int end, const double reach, const double rise, double *beside, double *above)
{
    double least = 1e30;
    for (int g = 0; g < links.ground_count; g++) {
        const navmesh_export *x = &navmeshes.items[links.grounds[g].item];
        if (links.grounds[g].asset != l->asset || x->agent != l->agent || !x->is) continue;
        double turn[3][3];
        physics_rotation_matrix(links.grounds[g].rot, turn);
        for (int i = 0; i < x->is->triangles; i++) {
            double t[3][3];
            for (int k = 0; k < 3; k++) {
                const float *v = &x->is->xyz[x->is->corners[i * 3 + k] * 3];
                for (int a = 0; a < 3; a++) t[k][a] = links.grounds[g].pos[a] + turn[a][0] * v[0] + turn[a][1] * v[1] + turn[a][2] * v[2];
            }
            double along[LINK_ALONG];
            const int count = link_along(l, end, (const double (*)[3])t, along);
            for (int s = 0; s < count; s++) {
                double p[3], off, up;
                for (int a = 0; a < 3; a++) p[a] = l->at[end][a] + l->aside[a] * along[s];
                link_from((const double (*)[3])t, p, &off, &up);
                const double lacks = fmax(off - reach, 0) + fmax(fabs(up) - rise, 0);
                if (lacks < least) least = lacks, *beside = off, *above = up;
            }
        }
    }
    return least < 1e30;
}

static void link_length(text *t, const double v)
{
    number(t, v < 0.1 ? ceil(v * 100) / 100 : round(v * 10) / 10);
    puts_(t, " m");
}

// Each scene's link with an end that no NavMesh there is near enough to, said with how far off the nearest is. What the build can't tell
// the match says as it runs: of ground that comes from a prefab, or moves
static void links_lost(void)
{
    for (int i = 0; i < links.count; i++) {
        const link_placed *l = &links.all[i];
        bool loose = false;
        for (int k = 0; k < links.loose_count && !loose; k++) loose = links.loose[k] == l->agent;
        const navmesh_agent *agent = NULL;
        for (int k = 0; k < navmeshes.agent_count && !agent; k++) agent = navmeshes.agents[k].id == l->agent ? &navmeshes.agents[k] : NULL;
        const bool wide = l->aside[0] != 0 || l->aside[2] != 0;
        for (int end = 0; end < 2 && agent && !loose; end++) {
            double beside = 0, above = 0;
            const double reach = wide ? 0 : agent->radius;
            if (l->moves[end] || !link_nearest(l, end, reach + 0.01, agent->climb + 0.01, &beside, &above)) continue;
            const bool off = beside > reach + 0.01, high = fabs(above) > agent->climb + 0.01;
            if (!off && !high) continue;
            text t = {0};
            putf(&t, "%s has a%s %s that %s ", l->said, l->called[0] == 'O' ? "n" : "", l->called, end ? "ends" : "starts");
            if (off) link_length(&t, beside), puts_(&t, " beside");
            if (off && high) puts_(&t, " and ");
            if (high) link_length(&t, fabs(above)), puts_(&t, above > 0 ? " above" : " below");
            putf(&t, " the nearest NavMesh, so no simulated agent crosses it. Move that end ");
            if (off && wide) puts_(&t, "over the NavMesh");
            else if (off) puts_(&t, "to within "), link_length(&t, agent->radius), puts_(&t, " of it");
            if (off && high) puts_(&t, " and ");
            if (high) puts_(&t, off ? "within " : "to within "), link_length(&t, agent->climb), puts_(&t, " of its height");
            puts_(&t, ", or bake the NavMesh again");
            say_warning_at(l->local, 0, 0, "%s", t.s);
            free(t.s);
        }
    }
}
