// Included by bridge.c. Unity's Layer Collision Matrix as the game's code changes it while it runs
// (Physics2D.IgnoreLayerCollision, SetLayerCollisionMask; box2d.purr, UseLayerMatrix).
//
// The match keeps the matrix (a singleton of the game's, which the Unity glue declares only for a game whose code
// changes it): for each of Unity's 32 layers, a bit for each layer its colliders meet. Such a game's colliders are
// baked on their layer's category with a mask of every layer, their filter `layered`, so each shape asks the world's
// custom filter (fixture_def), which asks the matrix (layers_meet) while Box2D steps. Once a tick, before the step,
// UseLayerMatrix hands it to C (b2t_layer_rows), and where it changed since the last step, has Box2D ask the filter
// again of each layered shape of a layer whose row changed (b2t_refilter_layers, b2World_RefilterCategories): a touch
// it now refuses ends at once, and the next step finds what it now lets be. The matrix is forgotten after the step and
// wherever a world is made or restored, as the ignored pairs are (ignored.inc), so the filter asked at any other time
// answers by the masks alone, as on every machine. The rows are noted into the world's stamp each step they're handed,
// as what the step does turns on them.

static uint32_t layer_rows[32];

// A category of one of Unity's layers' bits, as the glue bakes one: its layer, or -1 for any other category (none, a
// game's own of several bits or of a bit past 31), which the matrix says nothing of
static int layer_of_category(const uint64_t category)
{
    if (category == 0 || category > UINT32_MAX || (category & (category - 1)) != 0) return -1;
    int layer = 0;
    while ((category >> layer) != 1) layer++;
    return layer;
}

// Each layer's row has the other's: whichever of the two Box2D asks first, as a category and a mask are each asked of the
// other. (Unity's matrix is the same both ways, which the glue keeps it; a game's own rows may not be)
static bool layers_meet(const b2ShapeId x, const b2ShapeId y)
{
    const int a = layer_of_category(b2Shape_GetFilter(x).categoryBits);
    const int b = layer_of_category(b2Shape_GetFilter(y).categoryBits);
    return a < 0 || b < 0 || ((layer_rows[a] >> b & 1) != 0 && (layer_rows[b] >> a & 1) != 0);
}

// The matrix the step to come asks: `rows[i]` has bit j where layer i meets layer j, as Unity's
// Physics2D.GetLayerCollisionMask(i) has it; a row past `count` meets every layer. Takes the stamp, as what changes C's
// world does, which keeps the system that calls it on one thread
void b2t_layer_rows(const int32_t *rows, const int32_t count, int64_t *stamp)
{
    (void)stamp; // The step's to say
    for (int i = 0; i < 32; i++) layer_rows[i] = i < count ? (uint32_t)rows[i] : UINT32_MAX;
    layer_rows_on = true;
    if (active) note('L', layer_rows, sizeof layer_rows);
}

// Has Box2D ask the filter again of every layered shape on one of `layers` (a bit for each of Unity's layers): their
// rows of the matrix changed
void b2t_refilter_layers(const int64_t layers, int64_t *stamp)
{
    (void)stamp;
    if (!active || !active->made || (layers & 0xFFFFFFFF) == 0) return;
    b2World_RefilterCategories(active->id, (uint64_t)layers & 0xFFFFFFFF);
    note('l', &layers, sizeof layers);
}
