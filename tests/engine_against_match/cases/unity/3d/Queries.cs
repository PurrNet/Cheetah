// Rays, casts and overlaps: what they find of each shape, how many times and in what order
using EngineAgainstMatch;
using UnityEngine;

public class Queries3D : Cases3D
{
    const string Hit = "hit distance point normal", Many = "count nearest farthest sum";

    protected override void Make()
    {
        Rays();
        Casts();
        Overlaps();
        Several();
        Masks();
        Moments();
    }

    // The match's first tick finds nothing, as the page says: `queries/first_tick` shows that, and the rest begin after
    void Asking(string name, string says, params Allowed[] allow)
    {
        Scenario("queries/" + name, 0.5f, says, allow);
        After(0.1f);
    }

    static GameObject Asker(string script, Vector3 at, params object[] values) => Script(Thing("Asker", at), script, values);

    // One of each shape a ray may meet, each at x = 0 with its face toward -x
    static GameObject Target(string kind)
    {
        switch (kind)
        {
            case "box": return Box("Target", V(0, 0), V(1, 2, 2));
            case "box_turned": return Box("Target", V(0, 0), V(1, 2, 2), V(0, 30, 20));
            case "sphere": return Ball("Target", V(0, 0.2f), 1);
            case "capsule": return Capsule("Target", V(0, 0), 0.5f, 3, V(20, 0, 10));
            case "mesh": return Hollow("Target", false);
            case "convex": return Hollow("Target", true);
            case "scaled": var it = Box("Target", V(0, 0), Vector3.one, V(0, 20, 0)); it.transform.localScale = V(1, 3, 2); return it;
            case "compound":
                it = Body(Thing("Target"), 1, false);
                Box("Near", V(-0.5f, 0), V(0.5f, 2, 2), default, it);
                Box("Far", V(1, 0), V(0.5f, 2, 2), default, it);
                return it;
            default: // A box under a plain parent that is turned and scaled
                it = Thing("Parent", V(0.5f, 0), V(0, 90, 0));
                it.transform.localScale = V(2, 2, 2);
                return Box("Target", V(0, 0), V(1, 1, 0.5f), default, it);
        }
    }

    static readonly string[] Kinds = { "box", "box_turned", "sphere", "capsule", "mesh", "convex", "scaled", "compound", "parent" };

    /// <summary>A trough along z, open toward -x: its cut is a U on its side, which isn't convex. One mesh, closed.</summary>
    static GameObject Hollow(string name, bool convex)
    {
        var cut = new[] { new Vector2(-1, -1), new Vector2(1, -1), new Vector2(1, 1), new Vector2(-1, 1), new Vector2(-1, 0.5f), new Vector2(0.5f, 0.5f), new Vector2(0.5f, -0.5f), new Vector2(-1, -0.5f) };
        var corners = new Vector3[16];
        for (var i = 0; i < 8; i++)
        {
            corners[i] = new Vector3(cut[i].x, cut[i].y, -1);
            corners[i + 8] = new Vector3(cut[i].x, cut[i].y, 1);
        }
        // Its two ends are three boxes' faces each, and a side goes round
        var ends = new[] { 0, 7, 6, 0, 6, 1, 1, 6, 5, 1, 5, 2, 2, 5, 4, 2, 4, 3 };
        var triangles = new System.Collections.Generic.List<int>();
        for (var i = 0; i < ends.Length; i += 3)
        {
            triangles.AddRange(new[] { ends[i], ends[i + 1], ends[i + 2] });
            triangles.AddRange(new[] { ends[i] + 8, ends[i + 2] + 8, ends[i + 1] + 8 });
        }
        for (var i = 0; i < 8; i++)
        {
            var j = (i + 1) % 8;
            triangles.AddRange(new[] { i, j, j + 8, i, j + 8, i + 8 });
        }
        return Shape(name, default, corners, triangles.ToArray(), convex);
    }

    void Rays()
    {
        Scenario("queries/first_tick", 0.5f, "A ray in each tick, from the first on.");
        Target("box");
        Watch(Asker("RayAsker", V(-5, 0)), Hit);
        foreach (var kind in Kinds)
        {
            Asking($"ray_{kind}", $"A ray at a {kind.Replace('_', ' ')}.", Number(0.02f));
            Target(kind);
            Watch(Asker("RayAsker", V(-5, 0.1f, 0.1f)), Hit);
            Asking($"ray_{kind}_all", $"RaycastAll through a {kind.Replace('_', ' ')} from its left.", Number(0.02f));
            Target(kind);
            Watch(Asker("RayAllAsker", V(-5, 0.7f, 0.1f)), Many);
        }
        Asking("ray_from_inside", "A ray that begins in a box: Unity's doesn't meet it.");
        Target("box");
        Box("Behind", V(4, 0), Vector3.one);
        Watch(Asker("RayAsker", V(0, 0)), Hit);
        Asking("ray_from_inside_mesh", "A ray that begins in a closed mesh: Unity's passes its faces from behind.");
        Hollow("Target", false);
        Watch(Asker("RayAsker", V(0.75f, 0)), Hit);
        Asking("ray_short", "A ray whose distance ends 1 cm before a box.");
        Target("box");
        Watch(Asker("RayAsker", V(-5, 0), "far", 4.49f), Hit);
        Asking("ray_not_normal", "A ray whose direction isn't of length 1.");
        Target("box");
        Watch(Asker("RayAsker", V(-5, 0), "way", V(3, 0, 0.5f)), Hit);
        Asking("ray_no_direction", "A ray whose direction is zero.");
        Target("box");
        Watch(Asker("RayAsker", V(-5, 0), "way", V(0, 0)), "hit distance");
        Asking("ray_along_face", "A ray that runs along a box's top face.");
        Box("Target", V(0, -0.5f), V(4, 1, 4));
        Watch(Asker("RayAsker", V(-5, -0.001f)), Hit);
        Asking("ray_terrain", "A ray down on a terrain's slope.", Number(0.03f));
        var data = new TerrainData { heightmapResolution = 33, size = V(16, 4, 16) };
        var heights = new float[33, 33];
        for (var z = 0; z < 33; z++) for (var x = 0; x < 33; x++) heights[z, x] = x / 64f + z / 128f;
        data.SetHeights(0, 0, heights);
        Thing("Terrain", V(-8, 0, -8)).AddComponent<TerrainCollider>().terrainData = Saved(data, "Slope");
        Watch(Asker("RayAsker", V(1.3f, 10, 0.4f), "way", V(0, -1, 0.1f)), Hit);
        Asking("ray_hole", "A ray in a trigger's middle and at a box behind it: Unity meets the trigger first.");
        Trigger(Box("Zone", V(-2, 0), Vector3.one));
        Target("box");
        Watch(Asker("RayAsker", V(-5, 0)), Hit);
        Asking("ray_of_a_ray", "Physics.Raycast(new Ray(...)), and Linecast to a point beyond.");
        Target("sphere");
        Watch(Asker("RayForms", V(-5, 0)), "ray line lineShort down");
    }

    void Casts()
    {
        foreach (var kind in Kinds)
        {
            for (var how = 0; how < 3; how++)
            {
                Asking($"cast_{new[] { "sphere", "box", "capsule" }[how]}_{kind}", $"A {new[] { "SphereCast", "BoxCast", "CapsuleCast" }[how]} at a {kind.Replace('_', ' ')}.", Number(0.04f));
                Target(kind);
                Watch(Asker("CastAsker", V(-5, 0.1f, 0.1f), "how", how), Hit);
            }
        }
        Asking("cast_from_inside", "A SphereCast that begins in a box: Unity's passes it by.");
        Target("box");
        Box("Behind", V(4, 0), Vector3.one);
        Watch(Asker("CastAsker", V(0, 0)), Hit);
        Asking("cast_all_from_inside", "A SphereCastAll that begins in a box: Unity's has it at distance 0.");
        Target("box");
        Box("Behind", V(4, 0), Vector3.one);
        Watch(Asker("CastAllAsker", V(0, 0)), Many);
        Asking("cast_grazes", "A SphereCast that grazes a box's edge.", Number(0.06f));
        Target("box");
        Watch(Asker("CastAsker", V(-5, 1.2f)), Hit);
        Asking("cast_down", "A SphereCast down on a slope, as a character's ground check does.", Number(0.04f));
        Ramp(30);
        Watch(Asker("CastAsker", V(8, 7), "way", V(0, -1, 0)), Hit);
        Asking("sweep", "A body's SweepTest at a wall.", Number(0.03f));
        Wall(3);
        Watch(Script(Body(Box("Body", V(0, 1), Vector3.one, V(0, 20, 0)), 1, false), "Sweeper"), "hit distance");
    }

    void Overlaps()
    {
        foreach (var kind in Kinds)
        {
            Asking($"overlap_{kind}", $"OverlapSphere, OverlapBox and OverlapCapsule, and their Checks, on a {kind.Replace('_', ' ')}.");
            Target(kind);
            Watch(Asker("OverlapAsker", V(-0.9f, 0)), "spheres boxes capsules sphere box capsule");
            Asking($"overlap_{kind}_inside", $"The same, small and in the middle of a {kind.Replace('_', ' ')}.");
            Target(kind);
            Watch(Asker("OverlapAsker", V(0, 0), "size", 0.05f), "spheres boxes capsules sphere box capsule");
        }
        Asking("overlap_touching", "An OverlapSphere that just touches a box, and one a centimeter short of it.");
        Target("box");
        Watch(Asker("OverlapAsker", V(-1.01f, 0)), "spheres sphere");
        Asking("overlap_body_scripts", "An explosion's damage: OverlapSphere, and Listener of each collider's object: a body of three colliders is hurt thrice in Unity.");
        var body = Script(Body(Box("Target", V(0, 0), Vector3.one), 1, false), "Listener");
        body.AddComponent<SphereCollider>().center = V(0.5f, 0);
        body.AddComponent<BoxCollider>().center = V(0, 0.5f);
        Watch(Asker("Damager", V(0, 0)), "hurt");
        Asking("closest_point", "A box's ClosestPoint, a sphere's and a capsule's.");
        Watch(Script(Box("Target", V(0, 0), V(1, 2, 2), V(0, 30, 0)), "ClosestAsker", "from", V(-3, 2, 1)), "closest");
        Asking("penetration", "Physics.ComputePenetration of two boxes that overlap.");
        var first = Box("First", V(0, 0), Vector3.one);
        Watch(Script(Box("Second", V(0.7f, 0.1f), Vector3.one), "PenetrationAsker", "other", first), "overlaps way distance");
    }

    void Several()
    {
        Asking("all_row", "RaycastAll through five boxes in a row, which Unity gives in no promised order.");
        for (var i = 0; i < 5; i++) Box("Box" + i, V((i * 3) % 5 * 2, 0), Vector3.one);
        Watch(Asker("RayAllAsker", V(-5, 0)), Many);
        Asking("all_first", "RaycastAll's first element, unsorted: what a script that takes hits[0] has.");
        for (var i = 0; i < 5; i++) Box("Box" + i, V((i * 3) % 5 * 2, 0), Vector3.one);
        Watch(Asker("RayAllAsker", V(-5, 0)), "first");
        Asking("all_sorted", "RaycastAll sorted by distance with System.Array.Sort, as every page has it.");
        for (var i = 0; i < 5; i++) Box("Box" + i, V((i * 3) % 5 * 2, 0), Vector3.one);
        Watch(Asker("SortedAsker", V(-5, 0)), "count first second");
        Asking("non_alloc", "RaycastNonAlloc into an array of three, through five boxes.");
        for (var i = 0; i < 5; i++) Box("Box" + i, V(i * 2, 0), Vector3.one);
        Watch(Asker("NonAllocAsker", V(-5, 0)), "rays overlaps");
        Asking("non_alloc_all", "RaycastNonAlloc into an array of three, through two boxes.");
        for (var i = 0; i < 2; i++) Box("Box" + i, V(i * 2, 0), Vector3.one);
        Watch(Asker("NonAllocAsker", V(-5, 0)), "rays overlaps nearest");
        Asking("all_compound", "RaycastAll through a body of three colliders in a row: one hit each.");
        var body = Body(Thing("Target"), 1, false);
        for (var i = 0; i < 3; i++) Box("Part" + i, V(i * 2, 0), Vector3.one, default, body);
        Watch(Asker("RayAllAsker", V(-5, 0)), Many);
        Asking("all_two_on_one", "RaycastAll through an object with two box colliders.");
        var two = Box("Target", V(0, 0), Vector3.one);
        two.AddComponent<BoxCollider>().center = V(3, 0);
        Watch(Asker("RayAllAsker", V(-5, 0)), Many);
        Asking("all_cast", "SphereCastAll through five boxes.", Number(0.05f));
        for (var i = 0; i < 5; i++) Box("Box" + i, V((i * 3) % 5 * 2, 0), Vector3.one);
        Watch(Asker("CastAllAsker", V(-5, 0)), Many);
        Asking("who", "Whom a ray hit: the tag, the layer, the script and the place of what it met.");
        var coin = Script(Layer(Box("Target", V(1, 0.3f), Vector3.one), Enemy), "Listener");
        coin.tag = "Coin";
        Watch(Asker("WhoAsker", V(-5, 0)), "tagged layer scripted at");
        Asking("who_compound", "Whom a ray hit where the collider is a body's child: hit.transform is the body, hit.collider the child.");
        body = Script(Body(Thing("Target", V(1, 0.5f)), 1, false), "Listener");
        coin = Layer(Box("Part", V(0, -0.3f), Vector3.one, default, body), Enemy);
        coin.tag = "Coin";
        Watch(Asker("WhoAsker", V(-5, 0)), "tagged layer scripted at");
        Asking("whose_collider", "The same with hit.collider: its place and layer.");
        body = Body(Thing("Target", V(1, 0.5f)), 1, false);
        Layer(Box("Part", V(0, -0.3f), Vector3.one, default, body), Enemy);
        Watch(Asker("ColliderAsker", V(-5, 0)), "at layer");
    }

    void Masks()
    {
        Asking("mask", "A ray with a mask of Enemy passes a box of Default.");
        Target("box");
        Layer(Box("Behind", V(4, 0), Vector3.one), Enemy);
        Watch(Asker("RayAsker", V(-5, 0), "mask", 1 << Enemy), Hit);
        Asking("mask_by_name", "LayerMask.GetMask, NameToLayer and LayerToName in code.");
        Target("box");
        Layer(Box("Behind", V(4, 0), Vector3.one), Enemy);
        Watch(Asker("NamedMask", V(-5, 0)), "distance layer without");
        Asking("ignore_raycast", "A box of the layer Ignore Raycast: a ray with no mask passes it.");
        Layer(Target("box"), 2);
        Layer(Box("Behind", V(4, 0), Vector3.one), Enemy);
        Watch(Asker("PlainRay", V(-5, 0)), "distance");
        Asking("ignore_raycast_overlap", "An OverlapSphere with no mask on a box of Ignore Raycast: Unity's finds it.");
        Layer(Target("box"), 2);
        Watch(Asker("OverlapAsker", V(-0.9f, 0)), "spheres sphere");
        Asking("ghost", "A ray from a script of layer Ghost at a box of Default, which the matrix keeps apart: the ray meets it.");
        Target("box");
        Watch(Layer(Asker("RayAsker", V(-5, 0)), Ghost), Hit);
        foreach (var how in new[] { QueryTriggerInteraction.Ignore, QueryTriggerInteraction.Collide, QueryTriggerInteraction.UseGlobal })
        {
            Asking($"triggers_{how.ToString().ToLower()}", $"A ray at a trigger and a box behind it, with QueryTriggerInteraction.{how}.");
            Trigger(Box("Zone", V(-2, 0), Vector3.one));
            Target("box");
            Watch(Asker("TriggerRay", V(-5, 0), "how", (int)how), "distance");
        }
        Asking("disabled", "A ray at a box whose collider is off, and one behind it.");
        Target("box").GetComponent<Collider>().enabled = false;
        Box("Behind", V(4, 0), Vector3.one);
        Watch(Asker("RayAsker", V(-5, 0)), Hit);
        Asking("own_collider", "A script on a body casts a ray from its own middle down: it doesn't meet itself.");
        Ground(-2);
        Watch(Script(Body(Ball("Asker", V(0, 0)), 1, false), "RayAsker", "way", V(0, -1, 0)), Hit);
        Asking("own_child", "The same where the body has a collider below: a child's, which it meets.");
        Ground(-2);
        var body = Body(Ball("Asker", V(0, 0)), 1, false);
        Box("Foot", V(0, -1), V(1, 0.2f, 1), default, body);
        Watch(Script(body, "RayAsker", "way", V(0, -1, 0)), Hit);
    }

    void Moments()
    {
        Scenario("queries/moving", 1, "A ray in each tick at a box that a script moves by its transform.", Number(0.05f));
        After(0.1f);
        Script(Box("Target", V(0, 0), Vector3.one), "Mover", "move", V(1, 0));
        Watch(Asker("RayAsker", V(-5, 0)), Hit);
        Scenario("queries/moving_body", 1, "A ray in each tick at a kinematic body that MovePosition moves.", Number(0.08f));
        After(0.1f);
        Script(Body(Box("Target", V(0, 0), Vector3.one), 1, false, true), "Carrier");
        Watch(Asker("RayAsker", V(-5, 0)), Hit);
        Scenario("queries/falling", 1, "A ray in each tick down at a ball that falls.", Number(0.12f));
        After(0.1f);
        Body(Ball("Ball", V(0, 0)));
        Watch(Asker("RayAsker", V(0, 5), "way", V(0, -1, 0)), "hit distance");
        Scenario("queries/after_moving", 1, "A script moves a box and casts at it in the same tick: Unity's finds it where it was.");
        After(0.1f);
        var box = Box("Target", V(0, 0), Vector3.one);
        Watch(Asker("MoveThenAsk", V(-5, 0), "target", box), "before after");
        Scenario("queries/after_destroy", 1, "A script destroys a box and casts at it in the same tick, and in the next.");
        After(0.1f);
        box = Box("Target", V(0, 0), Vector3.one);
        Watch(Asker("DestroyThenAsk", V(-5, 0), "target", box), "hits");
        Scenario("queries/after_disable", 1, "A script turns a box's object off and casts at it in the same tick, and in the next.");
        After(0.1f);
        box = Box("Target", V(0, 0), Vector3.one);
        Watch(Asker("DestroyThenAsk", V(-5, 0), "target", box, "off", true), "hits");
        Scenario("queries/car", 2, "Four rays down from a body hold it up as springs, as an arcade car's suspension.", Place(0.1f, 3), Turn(6, 3));
        Ground();
        var car = Body(Box("Car", V(0, 1.5f), V(2, 0.4f, 4)), 10);
        Watch(Script(car, "Hover"), "place turn");
        Scenario("queries/bullet", 1, "A bullet of rays: each tick it casts as far as it goes, and stops at a wall.");
        Box("Wall", V(10, 0), V(0.05f, 3, 3));
        Watch(Script(Thing("Bullet"), "RayBullet"), "place stopped");
        Scenario("queries/turret", 2, "A turret looks for the nearest body in its reach, and turns to it if nothing is between.", Turn(4));
        After(0.1f);
        Script(Body(Ball("Runner", V(-6, 0, 4)), 1, false), "Spinner", "speed", V(5, 0, 0));
        Box("Wall", V(1.5f, 0, 2), V(1, 2, 0.2f));
        Watch(Script(Thing("Turret"), "Turret"), "turn sees");
        Scenario("queries/turret_default", 2, "The same, its local begun with default in place of null.", Turn(4, 2), Flag(3));
        After(0.1f);
        Script(Body(Ball("Runner", V(-6, 0, 4)), 1, false), "Spinner", "speed", V(5, 0, 0));
        Box("Wall", V(1.5f, 0, 2), V(1, 2, 0.2f));
        Watch(Script(Thing("Turret"), "DefaultTurret"), "turn sees");
    }
}
