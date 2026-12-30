// Meshes made in code and paths over them: FMatchMesh is
// packages/geometry's Mesh and FMatchNavMesh packages/navigation's NavMesh. A type that is a package's is a `decl` with
// its `purr` name, whose members and methods say theirs (`declared`): the project's own lowering reads its fields, and
// own_call calls it.
// Included by lower.c, above static_call.
//
// Both packages have y up, meters and triangles counterclockwise from their front. Unreal's z is up, so what they make
// or take has its y and z swapped, which turns a triangle over, and each is turned back: a mesh in a match of Unreal's
// is as if the package had made it with z up. Its lengths are the match's, centimeters. A nav mesh's are meters inside,
// as what the package takes for the same point is.

static char mesh_types[] =
    "UENUM(meta = (Purr = \"Navigation.PathStatus\")) enum class EPathStatus : uint8 { Complete, Partial, Invalid };\n"
    "USTRUCT(meta = (Purr = \"Geometry.Mesh\")) struct FMatchMesh { GENERATED_BODY()\n"
    "UPROPERTY(meta = (Purr = \"vertices\")) TArray<FVector> Vertices; UPROPERTY(meta = (Purr = \"indices\")) TArray<int32> Indices;\n"
    "UPROPERTY(meta = (Purr = \"normals\")) TArray<FVector> Normals; UPROPERTY(meta = (Purr = \"tangents\")) TArray<FVector4> Tangents;\n"
    "UPROPERTY(meta = (Purr = \"uvs\")) TArray<FVector2D> UVs;\n"
    "UFUNCTION(meta = (Purr = \"$s.TriangleCount()\")) int32 TriangleCount() const;\n"
    "UFUNCTION(meta = (Purr = \"$s.Valid()\")) bool IsValid() const;\n"
    "UFUNCTION(meta = (Purr = \"$s.GetBounds()\")) FBox GetBounds() const;\n"
    "UFUNCTION(meta = (Purr = \"$s.Clear()\")) void Clear();\n"
    "UFUNCTION(meta = (Purr = \"UnrealAddBox($s, $0, $1)\")) bool AddBox(FVector Center, FVector Size);\n"
    "UFUNCTION(meta = (Purr = \"UnrealAddGrid($s, $0, $1, $2, $3)\")) bool AddGrid(FVector Center, FVector2D Size, FIntPoint Cells, TArray<float> Heights = {});\n"
    "UFUNCTION(meta = (Purr = \"UnrealAddSphere($s, $0, $1, $2, $3)\")) bool AddSphere(FVector Center, float Radius, int32 Segments, int32 Rings);\n"
    "UFUNCTION(meta = (Purr = \"UnrealAddCylinder($s, $0, $1, $2, $3)\")) bool AddCylinder(FVector Center, float Radius, float Height, int32 Segments);\n"
    "UFUNCTION(meta = (Purr = \"$s.Append($0)\")) void Append(FMatchMesh Other);\n"
    "UFUNCTION(meta = (Purr = \"$s.Transform($0, $1, $2)\")) void Transform(FVector Offset, FQuat Rotation, FVector Scale = FVector(1));\n"
    "UFUNCTION(meta = (Purr = \"$s.Weld($0)\")) int32 Weld(float Tolerance);\n"
    "UFUNCTION(meta = (Purr = \"$s.FlipWinding()\")) void FlipWinding();\n"
    "UFUNCTION(meta = (Purr = \"$s.RecalculateNormals()\")) void RecalculateNormals();\n"
    "UFUNCTION(meta = (Purr = \"$s.RecalculateTangents()\")) bool RecalculateTangents(); };\n"
    "USTRUCT(meta = (Purr = \"Navigation.NavMesh\")) struct FMatchNavMesh { GENERATED_BODY()\n"
    "UPROPERTY(meta = (Purr = \"areas\")) TArray<int32> Areas; UPROPERTY(meta = (Purr = \"costs\")) TArray<float> Costs;\n"
    "UFUNCTION(meta = (Purr = \"UnrealNavMesh($0)\")) static FMatchNavMesh FromMesh(FMatchMesh Mesh);\n"
    "UFUNCTION(meta = (Purr = \"$s.TriangleCount()\")) int32 TriangleCount() const;\n"
    "UFUNCTION(meta = (Purr = \"UnrealFindPath($s, $0, $1, $2, $3)\")) EPathStatus FindPath(FVector From, FVector To, TArray<FVector>& Corners, int32 AreaMask = -1) const;\n"
    "UFUNCTION(meta = (Purr = \"UnrealNearest($s, $0, $1, $2)\")) int32 Nearest(FVector Point, FVector& OnSurface, int32 AreaMask = -1) const;\n"
    "UFUNCTION(meta = (Purr = \"UnrealRaycast($s, $0, $1, $2, $3)\")) bool Raycast(FVector From, FVector To, FVector& Hit, int32 AreaMask = -1) const; };\n";

// Functions of the match's own that a form calls, each written where one does
static const struct {
    const char *name, *code;
} own_code[] = {
    {"UnrealTurnUp(",
        "void UnrealTurnUp(mut Geometry.Mesh mesh, int vertex, int index)\n"
        "{\n"
        "    for (var i = vertex; i < mesh.vertices.count; i++)\n"
        "    {\n"
        "        mesh.vertices[i] = mesh.vertices[i].xzy;\n"
        "        mesh.normals[i] = mesh.normals[i].xzy;\n"
        "    }\n"
        "    for (var i = index; i + 2 < mesh.indices.count; i += 3)\n"
        "    {\n"
        "        int second = mesh.indices[i + 1];\n"
        "        mesh.indices[i + 1] = mesh.indices[i + 2];\n"
        "        mesh.indices[i + 2] = second;\n"
        "    }\n"
        "}"},
    {"UnrealAddBox(",
        "bool UnrealAddBox(mut Geometry.Mesh mesh, float3 center, float3 size)\n"
        "{\n"
        "    int vertex = mesh.vertices.count;\n"
        "    int index = mesh.indices.count;\n"
        "    if (!mesh.AddBox(center.xzy, size.xzy)) return false;\n"
        "    UnrealTurnUp(mesh, vertex, index);\n"
        "    return true;\n"
        "}"},
    {"UnrealAddGrid(",
        "bool UnrealAddGrid(mut Geometry.Mesh mesh, float3 center, float2 size, int2 cells, List<float> heights)\n"
        "{\n"
        "    int vertex = mesh.vertices.count;\n"
        "    int index = mesh.indices.count;\n"
        "    if (!mesh.AddGrid(center.xzy, size, cells, heights)) return false;\n"
        "    UnrealTurnUp(mesh, vertex, index);\n"
        "    return true;\n"
        "}"},
    {"UnrealAddSphere(",
        "bool UnrealAddSphere(mut Geometry.Mesh mesh, float3 center, float radius, int segments, int rings)\n"
        "{\n"
        "    int vertex = mesh.vertices.count;\n"
        "    int index = mesh.indices.count;\n"
        "    if (!mesh.AddSphere(center.xzy, radius, segments, rings)) return false;\n"
        "    UnrealTurnUp(mesh, vertex, index);\n"
        "    return true;\n"
        "}"},
    {"UnrealAddCylinder(",
        "bool UnrealAddCylinder(mut Geometry.Mesh mesh, float3 center, float radius, float height, int segments)\n"
        "{\n"
        "    int vertex = mesh.vertices.count;\n"
        "    int index = mesh.indices.count;\n"
        "    if (!mesh.AddCylinder(center.xzy, radius, height, segments)) return false;\n"
        "    UnrealTurnUp(mesh, vertex, index);\n"
        "    return true;\n"
        "}"},
    {"UnrealNavMesh(",
        "Navigation.NavMesh UnrealNavMesh(Geometry.Mesh mesh)\n"
        "{\n"
        "    mut Navigation.NavMesh nav = default;\n"
        "    if (!mesh.Valid()) return nav; // Whose paths are Invalid\n"
        "    nav.vertices.Resize(mesh.vertices.count);\n"
        "    for (var i = 0; i < mesh.vertices.count; i++) nav.vertices[i] = mesh.vertices[i].xzy / 100;\n"
        "    for (var i = 0; i + 2 < mesh.indices.count; i += 3)\n"
        "    {\n"
        "        float3 a = mesh.vertices[mesh.indices[i]];\n"
        "        float3 up = Math.Cross(mesh.vertices[mesh.indices[i + 1]] - a, mesh.vertices[mesh.indices[i + 2]] - a);\n"
        "        if (!(up.z > 0) || up.z * up.z < Math.Dot(up, up) * 0.000001) continue; // A wall or a ceiling\n"
        "        nav.indices.Add(mesh.indices[i]);\n"
        "        nav.indices.Add(mesh.indices[i + 2]);\n"
        "        nav.indices.Add(mesh.indices[i + 1]);\n"
        "    }\n"
        "    nav.Build();\n"
        "    return nav;\n"
        "}"},
    {"UnrealFindPath(",
        "Navigation.PathStatus UnrealFindPath(Navigation.NavMesh nav, float3 from, float3 to, mut List<float3> corners, int mask)\n"
        "{\n"
        "    Navigation.PathStatus status = nav.FindPath(from.xzy / 100, to.xzy / 100, mask, corners);\n"
        "    for (var i = 0; i < corners.count; i++) corners[i] = corners[i].xzy * 100;\n"
        "    return status;\n"
        "}"},
    {"UnrealNearest(",
        "int UnrealNearest(Navigation.NavMesh nav, float3 at, mut float3 surface, int mask)\n"
        "{\n"
        "    int triangle = nav.Nearest(at.xzy / 100, mask, out var found);\n"
        "    surface = found.xzy * 100;\n"
        "    return triangle;\n"
        "}"},
    {"UnrealRaycast(",
        "bool UnrealRaycast(Navigation.NavMesh nav, float3 from, float3 to, mut float3 hit, int mask)\n"
        "{\n"
        "    bool blocked = nav.Raycast(from.xzy / 100, to.xzy / 100, mask, out var found);\n"
        "    hit = found.xzy * 100;\n"
        "    return blocked;\n"
        "}"},
    // navigation.inc's
    {"UnrealAgentNamed(", // An FName's is the same in capitals or small letters, as the editor writes one, and None the first
        "string UnrealAgentNamed(Navigation.AgentType agent)\n"
        "{\n"
        "    string name = agent.name.ToLower();\n"
        "    return name == \"none\" ? \"\" : name;\n"
        "}"},
    {"UnrealBakedPath(",
        "Navigation.PathStatus UnrealBakedPath(Navigation.AgentType agent, float3 from, float3 to, mut List<float3> corners, int mask)\n"
        "{\n"
        "    Navigation.PathStatus status = Navigation.BakedPath(UnrealAgentNamed(agent), from.xzy / 100, to.xzy / 100, mask, corners);\n"
        "    for (var i = 0; i < corners.count; i++) corners[i] = corners[i].xzy * 100;\n"
        "    return status;\n"
        "}"},
    {"UnrealBakedNearest(",
        "bool UnrealBakedNearest(Navigation.AgentType agent, float3 at, mut float3 ground, int mask)\n"
        "{\n"
        "    bool any = Navigation.BakedNearest(UnrealAgentNamed(agent), at.xzy / 100, mask, out var found);\n"
        "    ground = any ? found.xzy * 100 : at;\n"
        "    return any;\n"
        "}"},
    {"UnrealBakedRaycast(",
        "bool UnrealBakedRaycast(Navigation.AgentType agent, float3 from, float3 to, mut float3 hit, int mask)\n"
        "{\n"
        "    bool blocked = Navigation.BakedRaycast(UnrealAgentNamed(agent), from.xzy / 100, to.xzy / 100, mask, out var found);\n"
        "    hit = found.xzy * 100;\n"
        "    return blocked;\n"
        "}"},
    {"UnrealAgentFor(",
        "string UnrealAgentFor(Navigation.AgentType agent, float radius, float height)\n"
        "{\n"
        "    string name = UnrealAgentNamed(agent);\n"
        "    return name.length > 0 ? name : Navigation.AgentThatFits(radius / 100, height / 100);\n"
        "}"},
    {"UnrealSends(", "void UnrealSends(mut Navigation.Walker way, float3 to) { Navigation.Sends(way, to.xzy / 100); }"},
    {"UnrealSetsOff(", // By a new way: there may be a better one than it had, now that something else is in it
        "void UnrealSetsOff(mut Navigation.Walker way, bool anew)\n"
        "{\n"
        "    if (anew) way.route = default;\n"
        "}"},
    {"UnrealHeads(",
        "bool UnrealHeads(mut Navigation.Walker way, float3 feet, float height, float near) { return Navigation.Heads(way, feet.xzy / 100, height / 100, near / 100); }"},
    // links.inc's
    {"UnrealHeadsOver(",
        "bool UnrealHeadsOver(mut Navigation.Walker way, float3 feet, float height, float near, bool stands) { return Navigation.Heads(way, feet.xzy / 100, height / 100, near / 100, stands); }"},
    {"UnrealSetsOffOver(", // One that stands leaves the link it was on, and one that's in the air over it goes to its end first
        "void UnrealSetsOffOver(mut Navigation.Walker way, bool anew, bool stands)\n"
        "{\n"
        "    if (!anew) return;\n"
        "    if (stands) way.over = default;\n"
        "    if (!Navigation.OnLink(way)) way.route = default;\n"
        "}"},
    {"UnrealWayStands(", // On a link that's on no ground
        "float3 UnrealWayStands(Navigation.Walker way) { return (Navigation.OnLink(way) ? way.position : way.at).xzy * 100; }"},
    {"UnrealWayPointsOver(", // ...and on over each link of its path
        "List<float3> UnrealWayPointsOver(Navigation.Walker way, bool goes)\n"
        "{\n"
        "    mut List<float3> points = UnrealWayPoints(way, goes);\n"
        "    if (!goes) return points;\n"
        "    foreach (var leg in way.route.ahead)\n"
        "        foreach (var corner in leg.corners) points.Add(Navigation.OutOf(leg, corner).xzy * 100);\n"
        "    return points;\n"
        "}"},
    {"UnrealHasAgent(", "bool UnrealHasAgent(int agents, int which) { return which >= 0 && which < 31 && (agents & (1 << which)) != 0; }"},
    {"UnrealAddAgent(", "void UnrealAddAgent(mut int agents, int which) { if (which >= 0 && which < 31) agents |= 1 << which; }"},
    {"UnrealSuggestArc(", // As UGameplayStatics::SuggestProjectileVelocity_CustomArc: none where no throw at that angle gets there
        "bool UnrealSuggestArc(mut float3 velocity, float3 from, float3 to, float gravity, float instead, float arc)\n"
        "{\n"
        "    velocity = float3(0);\n"
        "    float3 way = to - from;\n"
        "    float far = Math.Length(way);\n"
        "    if (far <= 0.0001) return false;\n"
        "    float falls = Math.Abs(instead) <= 0.0001 ? gravity : instead;\n"
        "    float3 aim = Math.Normalize(Math.Lerp(float3(0, 0, 1), way / far, arc));\n"
        "    float angle = Math.Atan2(aim.z, Math.Length(aim.xy));\n"
        "    float across = Math.Length(way.xy);\n"
        "    float slow = Math.Cos(angle);\n"
        "    float square = falls * across * across * 0.5 / ((way.z - across * Math.Tan(angle)) * slow * slow);\n"
        "    if (!(square >= 0)) return false;\n"
        "    velocity = aim * Math.Sqrt(square);\n"
        "    return true;\n"
        "}"},
    {"UnrealWayPoints(",
        "List<float3> UnrealWayPoints(Navigation.Walker way, bool goes)\n"
        "{\n"
        "    mut List<float3> points = [];\n"
        "    for (var i = 0; goes && i < way.route.corners.count; i++) points.Add(Navigation.OutOf(way, way.route.corners[i]).xzy * 100);\n"
        "    return points;\n"
        "}"},
    {"UnrealCapsuleOf(", // Its radius, half its height, and how far its feet are under its Actor's place
        "float3 UnrealCapsuleOf(World world, Entity e)\n"
        "{\n"
        "    if (!world.TryGet<Box3D.Capsule>(e, out var capsule)) return float3(0);\n"
        "    return float3(capsule.radius, capsule.height * 0.5, capsule.height * 0.5 - capsule.offset.z);\n"
        "}"},
    {"UnrealSayNoWay(",
        "void UnrealSayNoWay(Entity e, Navigation.AgentType agent, int mask, float3 feet, float3 to)\n"
        "{\n"
        "    string name = UnrealAgentNamed(agent);\n"
        "    string whose = name.length > 0 ? $\" for the agent {agent.name}\" : \"\";\n"
        "    var ground = Navigation.NearestSurface(name, feet.xzy / 100, mask);\n"
        "    if (!Navigation.Finite(to))\n"
        "        Debug.Log($\"Error: the Purr Path Following of entity {e} was sent to {to}, which is no place. It stays where it is\");\n"
        "    else if (ground.found)\n"
        "        Debug.Log($\"Error: the Purr Path Following of entity {e} has no way to {to}: its feet are at {feet}, and the nearest ground{whose} is at {ground.point.xzy * 100}. Put the Actor on the ground\");\n"
        "    else\n"
        "        Debug.Log($\"Error: the Purr Path Following of entity {e} has no way to {to}: the match has no ground{whose}. Add a Nav Mesh Bounds Volume to the level, choose Build > Build Paths and save, or give an Actor ground made in code with FMatchNavigation::SetGround\");\n"
        "}"},
    // texts.inc's
    {"UnrealName(", "string UnrealName(string name) { return name.ToLower() == \"none\" ? \"\" : name; }"},
    {"UnrealNumbered(", "string UnrealNumbered(string name, int number) { return number == 0 ? name : name + \"_\" + (number - 1); }"},
    {"UnrealHasTag(", "bool UnrealHasTag(List<string> tags, string name) { return name.length != 0 && UnrealFindText(tags, name) >= 0; }"}, // finds.inc's
    {"UnrealNameText(", "string UnrealNameText(string name) { return name.length == 0 ? \"None\" : name; }"},
    // animator.inc's
    {"UnrealNameHash(", // An FName's is the same in capitals or small letters
        "int UnrealNameHash(string name)\n"
        "{\n"
        "    mut int crc = -1;\n"
        "    foreach (var one in name.ToLower().ToBytes())\n"
        "    {\n"
        "        crc = crc ^ int(one);\n"
        "        for (var i = 0; i < 8; i++) crc = ((crc >> 1) & 2147483647) ^ ((crc & 1) != 0 ? -306674912 : 0);\n"
        "    }\n"
        "    return ~crc;\n"
        "}"},
    {"UnrealIsState(",
        "bool UnrealIsState(Animator.StateInfo info, int state) { return info.state >= 0 && (info.shortNameHash == state || info.fullPathHash == state); }"},
    {"UnrealPlay(", // A time below 0 is none: a state that plays already goes on from where it is
        "void UnrealPlay(mut Animator.Animated a, int state, int layer, float time, bool seconds)\n"
        "{\n"
        "    Animator.Start(a);\n"
        "    int found = Animator.StateOfHash(a.controller, state, layer);\n"
        "    int at = Animator.PlayedLayer(a.controller, found, layer);\n"
        "    if (at < 0) return;\n"
        "    mut var none = 0.0;\n"
        "    mut float from = float(none / none);\n"
        "    if (time >= 0)\n"
        "    {\n"
        "        float length = seconds ? Animator.StateLength(a.controller, a, at, found) : 1;\n"
        "        from = length > 0 ? time / length : 0;\n"
        "    }\n"
        "    Animator.Play(a, found, at, from);\n"
        "}"},
    {"UnrealCrossFade(",
        "void UnrealCrossFade(mut Animator.Animated a, int state, float duration, int layer, float offset, bool seconds)\n"
        "{\n"
        "    Animator.Start(a);\n"
        "    int found = Animator.StateOfHash(a.controller, state, layer);\n"
        "    int at = Animator.PlayedLayer(a.controller, found, layer);\n"
        "    if (at < 0) return;\n"
        "    float length = seconds ? Animator.StateLength(a.controller, a, at, found) : 1;\n"
        "    Animator.CrossFade(a, found, duration, seconds, at, length > 0 ? offset / length : 0);\n"
        "}"},
    {"UnrealStateNow(", // As Unreal's: a state is the current one from where its transition starts
        "string UnrealStateNow(Animator.Animated a, int layer)\n"
        "{\n"
        "    if (layer < 0 || layer >= a.layers.count) return \"\";\n"
        "    var play = a.layers[Animator.SourceLayer(a.controller, layer)];\n"
        "    int state = play.next >= 0 ? play.next : play.state;\n"
        "    return state >= 0 ? a.controller.stateNames[state] : \"\";\n"
        "}"},
    {"UnrealLayerOf(",
        "int UnrealLayerOf(Animator.Controller c, int layer)\n"
        "{\n"
        "    for (var i = 0; i < c.layers.count; i++)\n"
        "        if (c.layers[i].hash == layer) return i;\n"
        "    return -1;\n"
        "}"},
    {"UnrealLayerWeight(",
        "float UnrealLayerWeight(Animator.Animated a, int layer)\n"
        "{\n"
        "    int by = layer > 0 && layer < a.controller.layers.count ? a.controller.layers[layer].weightParameter : -1;\n"
        "    return by >= 0 ? Math.Saturate(Animator.Value(a, by)) : Animator.LayerWeight(a, layer);\n"
        "}"},
    {"UnrealSetLayerWeight(", // One whose weight is a variable's sets the variable
        "void UnrealSetLayerWeight(mut Animator.Animated a, int layer, float weight)\n"
        "{\n"
        "    int by = layer > 0 && layer < a.controller.layers.count ? a.controller.layers[layer].weightParameter : -1;\n"
        "    if (by >= 0) Animator.SetValue(a, by, weight);\n"
        "    else Animator.SetLayerWeight(a, layer, weight);\n"
        "}"},
    {"UnrealSocket(", // Where there's none, the Actor's own place, as Unreal's
        "Animator.BonePose UnrealSocket(Animator.Animated a, int bone)\n"
        "{\n"
        "    if (bone < 0 || bone >= a.controller.bones.count) return Animator.BonePose { };\n"
        "    return Animator.ModelPose(a, bone);\n"
        "}"},
    {"UnrealSocketPlace(",
        "float3 UnrealSocketPlace(float4x4 world, Animator.Animated a, int bone) { return Math.Mul(world, float4(UnrealSocket(a, bone).position, 1)).xyz; }"},
    {"UnrealSocketTurn(",
        "quaternion UnrealSocketTurn(float4x4 world, Animator.Animated a, int bone) { return Math.Mul(UnrealRotationOf(world), UnrealSocket(a, bone).rotation); }"},
    {"UnrealSocketAt(",
        "FTransform UnrealSocketAt(float4x4 world, Animator.Animated a, int bone)\n"
        "{\n"
        "    var at = UnrealSocket(a, bone);\n"
        "    return FTransform { Translation = Math.Mul(world, float4(at.position, 1)).xyz, Rotation = Math.Mul(UnrealRotationOf(world), at.rotation),\n"
        "        Scale3D = float3(Math.Length(world.c0.xyz), Math.Length(world.c1.xyz), Math.Length(world.c2.xyz)) * at.scale };\n"
        "}"},
    {"UnrealRootTurn(",
        "quaternion UnrealRootTurn(float4x4 world, Animator.Animated a)\n"
        "{\n"
        "    quaternion q = UnrealRotationOf(world);\n"
        "    return Math.Mul(Math.Mul(q, a.rootRotation), Math.Inverse(q));\n"
        "}"},
    {"UnrealClearMesh(",
        "void UnrealClearMesh(World world, Entity entity)\n"
        "{\n"
        "    if (world.Has<Box3D.MeshCollider>(entity)) entity.Remove(Box3D.MeshCollider);\n"
        "}"},
};

// What `purr`, a type's name, a form or a function's code, calls and names
static void own_need(lowering *l, const char *purr)
{
    if (!l->animator && strstr(purr, "Animator.")) l->animator = l->grew = true;
    l->uses_rotation |= strstr(purr, "UnrealRotationOf(") != NULL;
    for (size_t i = 0; i < sizeof own_code / sizeof *own_code; i++)
        if (!(l->own & 1ull << i) && strstr(purr, own_code[i].name)) {
            l->own |= 1ull << i;
            own_need(l, own_code[i].code);
        }
}

static void put_own(lowering *l)
{
    for (size_t i = 0; i < sizeof own_code / sizeof *own_code; i++)
        if (l->own & 1ull << i) put_code(l, own_code[i].code);
    if (l->said && l->navigates) sb_put(&l->held, "navigation\n"); // The editor has the levels' NavMeshes in the match (PurrNavBake.cpp)
    for (int i = 0; i < l->prog.decls.count; i++) {
        const decl *d = l->prog.decls.items[i];
        if (!d->meshes) continue;
        put(l, (loc){0}, "void UnrealSetMesh_" STR_FMT "(mut World world, Entity e, List<float3> vertices, List<int> indices)", STR_ARG(d->name));
        put(l, (loc){0}, "{");
        put(l, (loc){0}, "    if (!world.Has<Box3D.MeshCollider>(e)) %s.Add(Box3D.MeshCollider { vertices = vertices, indices = indices, friction = 0.7, bounce = 0.3 });", typed(d, "e"));
        put(l, (loc){0}, "    else world.Edit<Box3D.MeshCollider>(e, shape) { shape.vertices = vertices; shape.indices = indices; }");
        put(l, (loc){0}, "}");
    }
}

typedef VEC(char *) words;

// `form` with $s what it's called on and $0 and on what it's given
static char *formed(const char *form, const char *on, const words *given)
{
    sb out = {0};
    for (const char *c = form; *c;) {
        char *end;
        if (*c == '$' && c[1] == 's') {
            sb_put(&out, on);
            c += 2;
        } else if (*c == '$' && c[1] >= '0' && c[1] <= '9') {
            const long which = strtol(c + 1, &end, 10);
            if (which < given->count) sb_put(&out, given->items[which]);
            c = end;
        } else sb_printf(&out, "%c", *c++);
    }
    return out.data;
}

// What a T& of one is written to where it can't be handed over: another entity's, or an item of a container
typedef struct returned {
    value to;
    const char *from;
} returned;

// The component that `e`, a pointer, names, for a shared function that takes one: where it is, so that what the function
// changes of it stays. False after an error
static bool component_at(lowering *l, const expr *e, const method *m, const type *t, value *at)
{
    const value v = lower_expr(l, e);
    if (v.type->kind == K_BAD) return false;
    if (v.type->kind != K_OBJECT || !v.type->of || !is_a(v.type->of, t->of)) {
        SAY(l, e->at, "PUE0005: " STR_FMT " takes a " STR_FMT ", a component of an Actor's, and this is " STR_FMT, STR_ARG(m->name), STR_ARG(said_name(t)),
            STR_ARG(v.type->kind == K_NULL ? str_from("nullptr") : said_name(v.type)));
        if (v.type->kind == K_OBJECT && v.type->of && v.type->of->simulated && !v.type->of->component)
            NOTE(l, "name the Actor's own, by a UPROPERTY of its class, or find it: Other->FindComponentByClass<" STR_FMT ">()", STR_ARG(t->of->name));
        return false;
    }
    use(l, t->of);
    if (v.own) {
        reach_class(l, t->of, false);
        *at = (value){.s = self_of(l, t->of), .type = t, .simple = true, .place = true, .of = t->of};
        return true;
    }
    char *const who = once(l, v, v.type, e->at);
    *at = (value){.s = other(l, t->of, who), .type = t, .simple = v.simple, .place = true, .entity = who, .path = "", .of = t->of};
    return true;
}

static bool takes_component(const param *p)
{
    return p->type->kind == K_OBJECT && p->type->of && p->type->of->component;
}

static const part *copied(value to, bool sets);

// `s`, which `p` is given, as a local where changing `to` changes it (settled)
static char *given_beside(lowering *l, const value to, char *s, const param *p, const loc at)
{
    if (!takes_component(p)) return settled(l, to, s, p->type, false, at);
    if (!copied(to, false) || !strchr(s, '(')) return s;
    char *name = text("purrAt%d", ++l->made);
    put(l, at, "%s %s = %s;", part_name(p->type->of), name, s);
    return name;
}

#include "navigation.inc"

// A call of a package's own: `Ground.AddBox(Center, Size)`, `FMatchNavMesh::FromMesh(Ground)`, on nothing
static value own_call(lowering *l, const expr *call, const method *m, const value *on)
{
    value asked;
    if (navigates(l, call, m, &asked)) return asked;
    int least = 0;
    while (least < m->params.count && !m->params.items[least].value) least++;
    if (!takes(l, call, least, m->params.count)) {
        sb all = {0};
        for (int i = 0; i < m->params.count; i++)
            sb_printf(&all, "%s" STR_FMT "%s " STR_FMT "%s", i ? ", " : "", STR_ARG(said_name(m->params.items[i].type)), m->params.items[i].changes ? "&" : "", STR_ARG(m->params.items[i].name),
                m->params.items[i].value ? " (or none)" : "");
        NOTE(l, STR_FMT "(%s)", STR_ARG(m->name), all.data ? all.data : "");
        return lost(l);
    }
    if (on && !m->constant && !can_change(l, call->a->a, *on)) return lost(l);
    if (on && !m->constant) sets_avoids(l, call->a->a, *on, ""); // Movement->GroupsToAvoid.SetGroup(1)
    const char *const purr = way_over(l, m);
    if (!m->owner->shared) own_need(l, purr);
    if (m->returns->kind == K_STRUCT) use(l, m->returns->of);
    words given = {0};
    VEC(returned) back = {0};
    int changing = 0;
    for (int i = 0; i < m->params.count; i++) changing += m->params.items[i].changes || (takes_component(&m->params.items[i]) && !m->params.items[i].fixed);
    value there = {0}; // The one it changes of what it's given, where that is another entity's or a container's: handed over in place
    bool within = false;
    for (int i = 0; i < m->params.count; i++) {
        const param *p = &m->params.items[i];
        const expr *e = i < call->args.count ? call->args.items[i] : cpp_parse_value(&l->prog, p->value);
        const bool component = takes_component(p);
        value to;
        if (component && !component_at(l, e, m, p->type, &to)) return lost(l);
        if (component && p->fixed) {
            vec_push(given, on && !m->constant ? given_beside(l, *on, to.s, p, call->at) : to.s);
            continue;
        }
        if (!p->changes && !component) {
            char *s = p->type->kind == K_NAME && on ? name_value(l, e, on->state) : lower_as(l, e, p->type).s;
            vec_push(given, on && !m->constant ? settled(l, *on, s, p->type, false, call->at) : s);
            continue;
        }
        if (!component) to = lower_expr(l, e);
        if (to.type->kind == K_BAD) return lost(l);
        if (!same(to.type, p->type)) {
            SAY(l, e->at, "PUE0005: " STR_FMT " fills this in, so it's a " STR_FMT " of yours, and this is " STR_FMT, STR_ARG(m->name), STR_ARG(said_name(p->type)), STR_ARG(said_name(to.type)));
            return lost(l);
        }
        if (!component && !can_change(l, e, to)) return lost(l);
        if (!to.entity && !to.in) {
            write_to(l, to);
            vec_push(given, to.s);
            continue;
        }
        if ((p->reads || component) && changing == 1 && !(on && !m->constant)) {
            there = to;
            within = true;
            vec_push(given, "$");
            continue;
        }
        const returned one = {.to = to, .from = text("purrAt%d", ++l->made)};
        put(l, call->at, "mut %s %s = %s;", component ? part_name(p->type->of) : type_name(l, p->type, call->at), one.from, p->reads || component ? to.s : default_of(l, p->type, call->at));
        vec_push(given, text("%s", one.from));
        vec_push(back, one);
    }
    for (int i = 0; within && i < given.count; i++)
        if (strcmp(given.items[i], "$") != 0) given.items[i] = given_beside(l, there, given.items[i], &m->params.items[i], call->at);
    const bool gives = m->returns->kind != K_VOID, apart = within || (on && !m->constant && (on->entity || on->in));
    value v = made("", m->returns);
    if (!apart) {
        if (on && !m->constant) write_to(l, *on);
        v.s = formed(purr, on ? wrap(*on) : "", &given);
        if (!back.count) return v;
    }
    const bool kept = gives && l->line != call;
    const char *name = kept ? text("purrAt%d", ++l->made) : NULL;
    if (apart) { // Changed where it is, in an Edit of its entity or through a copy of its item
        char *const whole = formed(purr, !within ? "$" : on ? wrap(*on) : "", &given), *const at = strchr(whole, '$');
        *at = '\0';
        if (kept) put(l, call->at, "mut %s %s = %s;", type_name(l, m->returns, call->at), name, default_of(l, m->returns, call->at));
        put_change(l, call->at, within ? there : *on, kept ? text("%s = %s", name, whole) : whole, at + 1);
    } else put(l, call->at, "%s%s;", kept ? text("%s %s = ", type_name(l, m->returns, call->at), name) : "", v.s);
    for (int i = 0; i < back.count; i++) put_change(l, call->at, back.items[i].to, "", text(" = %s", back.items[i].from));
    if (!kept) return made("", &t_void);
    return (value){.s = (char *)(uintptr_t)name, .type = m->returns, .simple = true};
}

// The methods `d`, a package's own, has, `made` or called on one
static value own_method(lowering *l, const expr *call, decl *d, const str n, const value *on)
{
    use(l, d);
    const method *m = cpp_method(d, n);
    if (m && m->instead) {
        SAY(l, call->at, "PUE0007: %s", m->instead);
        return lost(l);
    }
    if (m && m->is_static == !on) return own_call(l, call, m, on);
    if (m && on) SAY(l, call->at, "PUE0007: " STR_FMT " makes one, and isn't called on one: write " STR_FMT "::" STR_FMT "(...)", STR_ARG(n), STR_ARG(d->name), STR_ARG(n));
    else if (m) {
        SAY(l, call->at, "PUE0007: " STR_FMT " is called on an " STR_FMT ", and this names none", STR_ARG(n), STR_ARG(d->name));
        NOTE(l, "keep one, as UPROPERTY() " STR_FMT " Name;, and write Name." STR_FMT "(...)", STR_ARG(d->name), STR_ARG(n));
    } else {
        SAY(l, call->at, "PUE0007: " STR_FMT " has no " STR_FMT " simulated code can call", STR_ARG(d->name), STR_ARG(n));
        sb all = {0};
        words has = {0};
        for (int i = 0; i < d->methods.count; i++)
            if (!d->methods.items[i]->instead) vec_push(has, str_to_cstr(d->methods.items[i]->name));
        for (int i = 0; i < has.count; i++) sb_printf(&all, "%s%s", !i ? "" : i + 1 < has.count ? ", " : " and ", has.items[i]);
        if (!has.count) sb_put(&all, d->space ? "none C++ can call" : "its fields alone. Share a function that takes one");
        if (str_eq_c(n, "GetTriangles")) NOTE(l, "it's the order Unreal draws them in, for this machine's code. In the match they are its Indices");
        else NOTE(l, "it has %s", all.data);
    }
    return lost(l);
}

// FMatchMesh::GetBounds's FBox
static value box_member(lowering *l, const value box, const loc at, const str n)
{
    if (str_eq_c(n, "Min") || str_eq_c(n, "Max")) return (value){.s = text("%s.%s", wrap(box), str_eq_c(n, "Min") ? "min" : "max"), .type = &t_vec3, .simple = box.simple};
    if (str_eq_c(n, "IsValid")) return (value){.s = text("%s.empty == false", wrap(box)), .type = &t_bool, .compound = true};
    SAY(l, at, "PUE0007: an FBox has no " STR_FMT " simulated code can read", STR_ARG(n));
    NOTE(l, "it has Min, Max, IsValid, GetCenter(), GetExtent() and GetSize()");
    return lost(l);
}

static value box_call(lowering *l, const expr *call, const value box, const str n)
{
    if (str_eq_c(n, "GetCenter") && takes(l, call, 0, 0)) return made(text("%s.Center()", wrap(box)), &t_vec3);
    if (str_eq_c(n, "GetExtent") && takes(l, call, 0, 0)) return made(text("%s.Extents()", wrap(box)), &t_vec3);
    if (str_eq_c(n, "GetSize") && takes(l, call, 0, 0)) return made(text("(%s.Extents() * 2.0)", wrap(box)), &t_vec3);
    return box_member(l, box, call->at, n);
}

// Body->SetMesh(Ground), Body->SetMesh(Vertices, Indices) and Body->ClearMesh(): what an Actor stands for in the match's
// physics, by its triangles. Box3D has them on a body that doesn't move, so it's one from then on. `e`: another Actor
static value mesh_call(lowering *l, const expr *call, const str n, const char *e, decl *of)
{
    const char *who = e ? e : me(l);
    if (str_eq_c(n, "ClearMesh")) {
        if (!takes(l, call, 0, 0)) return lost(l);
        own_need(l, "UnrealClearMesh(");
        put(l, call->at, "UnrealClearMesh(%s, %s);", world(l, false), who);
        return made("", &t_void);
    }
    static const type points = {.kind = K_LIST, .item = &t_vec3, .name = {"TArray<FVector>", 15}}, corners = {.kind = K_LIST, .item = &t_int, .name = {"TArray<int32>", 13}};
    if (!takes(l, call, 1, 2)) return lost(l);
    const char *vertices, *indices;
    if (call->args.count == 2) {
        vertices = arg(l, call, 0, &points);
        indices = arg(l, call, 1, &corners);
    } else {
        value mesh = lower_expr(l, call->args.items[0]);
        if (mesh.type->kind != K_STRUCT || !mesh.type->of->purr || strcmp(mesh.type->of->purr, "Geometry.Mesh") != 0) {
            if (mesh.type->kind != K_BAD) SAY(l, call->args.items[0]->at, "PUE0005: SetMesh takes an FMatchMesh, or a TArray<FVector> of points and a TArray<int32> of triangles, and this is " STR_FMT, STR_ARG(said_name(mesh.type)));
            return lost(l);
        }
        if (!mesh.simple) {
            const char *name = text("purrAt%d", ++l->made);
            put(l, call->at, "%s %s = %s;", type_name(l, mesh.type, call->at), name, mesh.s);
            mesh.s = (char *)(uintptr_t)name;
        }
        vertices = text("%s.vertices", wrap(mesh));
        indices = text("%s.indices", wrap(mesh));
    }
    use(l, of);
    of->meshes = true;
    put(l, call->at, "UnrealSetMesh_" STR_FMT "(%s, %s, %s, %s);", STR_ARG(of->name), world(l, true), who, vertices, indices);
    if (e) put_edit(l, call->at, "Box3D.Body", e, "purrOther.type = Box3D.BodyType.Static;");
    else put(l, call->at, "%s.type = Box3D.BodyType.Static;", body(l, true));
    return made("", &t_void);
}
