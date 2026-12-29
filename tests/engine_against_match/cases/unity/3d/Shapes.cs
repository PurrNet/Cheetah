// Colliders of each kind, at each scale, alone and as parts of a body
using EngineAgainstMatch;
using UnityEngine;

public class Shapes3D : Cases3D
{
    protected override void Make()
    {
        Kinds();
        Scaled();
        Compounds();
        Parents();
        Prefabs();
    }

    // A ball let fall on what `make` makes at (0, 0, 0) shows where its surface is
    void Probed(string name, string says, System.Action make, Vector3 from)
    {
        Scenario(name, 2, says);
        After(1.5f); // It lies there by then
        make();
        var ball = Body(Ball("Ball", from, 0.25f));
        ball.GetComponent<Rigidbody>().constraints = RigidbodyConstraints.FreezePositionX | RigidbodyConstraints.FreezePositionZ | RigidbodyConstraints.FreezeRotation;
        Watch(ball, "place");
    }

    void Kinds()
    {
        Probed("kinds/box", "A ball falls on a box whose Center is off its object.", () => Box("Shape", V(0, 0), V(2, 1, 2)).GetComponent<BoxCollider>().center = V(0.5f, 0.3f), V(1.2f, 3));
        Probed("kinds/sphere", "A ball falls beside the top of a sphere whose Center is off its object.", () => Ball("Shape", V(0, 0), 1).GetComponent<SphereCollider>().center = V(0.2f, 0.3f), V(0.6f, 3));
        foreach (var axis in new[] { 0, 1, 2 })
            Probed($"kinds/capsule_{"xyz"[axis]}", $"A ball falls on a capsule along its {"XYZ"[axis]}.", () => Capsule("Shape", V(0, 0), 0.5f, 3).GetComponent<CapsuleCollider>().direction = axis, V(0.3f, 4, 0.2f));
        Probed("kinds/capsule_short", "A ball falls on a capsule whose Height is less than twice its Radius: a sphere.", () => Capsule("Shape", V(0, 0), 0.5f, 0.4f), V(0, 3));
        Probed("kinds/mesh", "A ball falls on a slope of a mesh that isn't convex.", () => Valley("Shape", false), V(1, 3));
        Probed("kinds/mesh_inside", "A ball falls into the valley of a mesh that isn't convex.", () => Valley("Shape", false), V(0, 3));
        Probed("kinds/mesh_convex", "A ball falls on the same mesh with Convex on: the valley is filled.", () => Valley("Shape", true), V(0, 3));
        Probed("kinds/mesh_from_behind", "A ball falls on a mesh's quad from behind it: Unity lets it through.", () => Quad("Shape", 2, V(0, 0), V(180, 0)), V(0, 3));
        Probed("kinds/several", "An object with three colliders of a kind each its own place.", () =>
        {
            var its = Box("Shape", V(0, 0), Vector3.one);
            its.AddComponent<BoxCollider>().center = V(2, 1);
            its.AddComponent<SphereCollider>().center = V(-2, 0);
        }, V(2.2f, 4));
        Probed("kinds/disabled", "A ball falls through a collider that is off in the Inspector.", () => Box("Shape", V(0, 0), V(2, 1, 2)).GetComponent<Collider>().enabled = false, V(0, 3));
        Probed("kinds/inactive", "A ball falls through a floor whose object is off.", () => Box("Shape", V(0, 0), V(2, 1, 2)).SetActive(false), V(0, 3));
        Probed("kinds/negative_size", "A box collider with a size of -2.", () => Box("Shape", V(0, 0), V(-2, 1, 2)), V(0.5f, 3));
    }

    void Scaled()
    {
        foreach (var (name, scale) in new[] { ("even", V(2, 2, 2)), ("uneven", V(3, 1.5f, 0.5f)), ("mirrored", V(-1.5f, 1.5f, 1.5f)), ("flat", V(4, 0.2f, 4)) })
        {
            Probed($"scaled/box_{name}", $"A ball falls on a box whose object is scaled {scale}.", () => Box("Shape", V(0, 0), V(1, 1, 1)).transform.localScale = scale, V(0.4f, 4));
            Probed($"scaled/sphere_{name}", $"A ball falls on a sphere whose object is scaled {scale}: Unity takes the largest.", () => Ball("Shape", V(0, 0), 0.5f).transform.localScale = scale, V(0.2f, 4));
            Probed($"scaled/capsule_{name}", $"A ball falls on a capsule whose object is scaled {scale}.", () => Capsule("Shape", V(0, 0), 0.5f, 2).transform.localScale = scale, V(0, 6));
            Probed($"scaled/capsule_{name}_side", $"A ball falls by the side of that capsule, lying down.", () =>
            {
                var its = Capsule("Shape", V(0, 0), 0.5f, 2);
                its.GetComponent<CapsuleCollider>().direction = 0;
                its.transform.localScale = scale;
            }, V(0.7f, 6));
            Probed($"scaled/mesh_{name}", $"A ball falls on a mesh whose object is scaled {scale}.", () => Valley("Shape", false).transform.localScale = scale, V(0.5f, 6));
            Probed($"scaled/center_{name}", $"A ball falls on a box with a Center, whose object is scaled {scale}.", () =>
            {
                var its = Box("Shape", V(0, 0), V(1, 1, 1));
                its.GetComponent<BoxCollider>().center = V(0.4f, 0.5f);
                its.transform.localScale = scale;
            }, V(0.6f, 6));
        }
        Scenario("scaled/body", 2, "A body whose object is scaled (2, 0.5, 1) lands.", Soft);
        Ground();
        var scaled = Body(Box("Box", V(0, 2), Vector3.one));
        scaled.transform.localScale = V(2, 0.5f, 1);
        Watch(scaled, "place turn size");
        Scenario("scaled/turned_child", 2, "A box turned 45 degrees under a parent scaled (3, 1, 1), which skews it: a ball falls on it.");
        After(1.5f);
        var parent = Thing("Parent");
        parent.transform.localScale = V(3, 1, 1);
        Box("Shape", V(0, 0), Vector3.one, V(0, 0, 45), parent);
        var probe = Body(Ball("Ball", V(0.4f, 4), 0.25f));
        probe.GetComponent<Rigidbody>().constraints = RigidbodyConstraints.FreezePositionX | RigidbodyConstraints.FreezePositionZ | RigidbodyConstraints.FreezeRotation;
        Watch(probe, "place");
        foreach (var (name, says, when) in new[] { ("", "", 8), ("_asleep", ", which has fallen asleep", 80) })
        {
            Scenario($"scaled/grows{name}", 3, $"A script scales a floor up under a ball{says}.", Place(0.25f, 8));
            Watch(Script(Box("Floor", V(0, 0), V(2, 1, 2)), "Scaler", "to", V(1, 2, 1), "when", when), "size");
            Watch(Body(Ball("Ball", V(0, 1))), "place");
            Scenario($"scaled/body_grows{name}", 3, $"A script scales a ball on a floor up{says}.", Place(0.25f, 8));
            Ground();
            Watch(Script(Body(Ball("Ball", V(0, 0.5f))), "Scaler", "to", V(2, 2, 2), "when", when), "place size");
        }
    }

    void Compounds()
    {
        Scenario("compounds/hammer", 4, "A hammer of two boxes, its head a child, falls and lies down.", Place(0.15f, 5), Turn(10, 5));
        Ground();
        var hammer = Body(Box("Hammer", V(0, 2), V(0.2f, 2, 0.2f)), 2);
        Box("Head", V(0, 1), V(1, 0.4f, 0.4f), default, hammer);
        Watch(hammer, "place");
        Scenario("compounds/spins", 2, "A body with a part to one side is hit at its object's place: it turns, as its center of mass is elsewhere.", Turn(6), Place(0.05f));
        var odd = Body(Box("Body", V(0, 0), Vector3.one), 2, false);
        Box("Part", V(1.5f, 0), Vector3.one, default, odd);
        Watch(Script(odd, "PointPusher", "force", V(0, 0, 4), "at", V(0, 0)), "place turn");
        Scenario("compounds/turned_part", 2, "A body whose part is turned 45 degrees lands on the part's edge.", Place(0.15f, 3));
        Ground();
        var body = Body(Thing("Body", V(0, 2)));
        body.GetComponent<Rigidbody>().constraints = RigidbodyConstraints.FreezeRotation;
        Box("Part", V(0, 0), Vector3.one, V(0, 0, 45), body);
        Watch(body, "place");
        Scenario("compounds/scaled_part", 2, "A body whose part is scaled 2 lands on it.", Soft);
        Ground();
        body = Body(Thing("Body", V(0, 3)));
        Box("Part", V(0, 0), Vector3.one, default, body).transform.localScale = V(2, 2, 2);
        Watch(body, "place turn");
        Scenario("compounds/part_off", 2, "A body with a part whose object is off falls past where the part would stop it.", Soft);
        Box("Ledge", V(1.5f, 0), Vector3.one);
        Ground(-3);
        body = Body(Box("Body", V(0, 2), Vector3.one));
        Box("Part", V(1.5f, 0), Vector3.one, default, body).SetActive(false);
        Watch(body, "place turn");
        Scenario("compounds/part_turned_off", 2, "A script turns off the part a body hangs by.", Place(0.1f, 3), Turn(8, 3));
        Box("Ledge", V(1.5f, 0), Vector3.one);
        body = Body(Box("Body", V(0, 1), Vector3.one));
        body.GetComponent<Rigidbody>().constraints = RigidbodyConstraints.FreezeRotation;
        var part = Box("Part", V(1.5f, 0), Vector3.one, default, body);
        Watch(Script(body, "Ender", "target", part, "how", 1), "place");
        Scenario("compounds/part_moves", 2, "A script moves a part of a body in the air, which hits a wall by it.", Place(0.15f, 3), Turn(12, 3));
        Ground();
        body = Body(Box("Body", V(0, 0.5f), Vector3.one));
        part = Script(Box("Part", V(0, 0.5f), V(0.5f, 0.5f, 0.5f), default, body), "Mover", "move", V(0, 1), "until", 50);
        Watch(part, "place");
        Watch(body, "place");
        Scenario("compounds/body_in_body", 2, "A body under another body's object: each falls by itself.", Soft);
        Ground();
        var above = Body(Box("Above", V(0, 4), Vector3.one));
        var under = Body(Box("Under", V(3, 0), Vector3.one, default, above));
        Watch(above, "place");
        Watch(under, "place");
        Scenario("compounds/kinematic_child", 2, "A kinematic body under a body that falls goes with it.", Soft);
        Ground();
        above = Body(Box("Above", V(0, 4), Vector3.one));
        under = Body(Box("Under", V(3, 0), Vector3.one, default, above), 1, false, true);
        Watch(above, "place");
        Watch(under, "place");
    }

    // The body's object is under plain ones, which have no script
    void Parents()
    {
        foreach (var (name, at, turned, scale) in new[] {
            ("moved", V(2, 1, 3), V(0, 0), V(1, 1, 1)), ("turned", V(0, 0), V(0, 90), V(1, 1, 1)), ("tipped", V(0, 0), V(0, 0, 90), V(1, 1, 1)),
            ("scaled", V(1, 0), V(0, 0), V(2, 2, 2)), ("mirrored", V(1, 0), V(0, 0), V(-1, 1, 1)), ("uneven", V(0, 0), V(0, 0), V(2, 1, 0.5f)), ("all", V(1, 2, 3), V(20, 40, 60), V(1.5f, 1.5f, 1.5f)) })
        {
            Scenario($"parents/falls_{name}", 2, $"A box under a plain parent that is {name} falls on a floor.", Place(0.15f, 4), Turn(10, 4));
            Ground(-2);
            var parent = Thing("Parent", at, turned);
            parent.transform.localScale = scale;
            var box = Body(Box("Box", V(1, 1, 0.5f), Vector3.one, default, parent));
            if (name == "all") box.GetComponent<Rigidbody>().constraints = RigidbodyConstraints.FreezeRotation;
            Watch(box, "place turn");
            Scenario($"parents/pushed_{name}", 1.5f, $"A box under a plain parent that is {name} is pushed along +x and turned.", Turn(8), Place(0.05f));
            parent = Thing("Parent", at, turned);
            parent.transform.localScale = scale;
            Watch(Script(Body(Box("Box", V(1, 1, 0.5f), Vector3.one, default, parent), 1, false), "Pusher", "force", V(3, 0), "torque", V(0, 0.3f), "how", 1), "place turn");
            Scenario($"parents/carried_{name}", 2, $"A kinematic body under a plain parent that is {name} is moved by MovePosition.");
            parent = Thing("Parent", at, turned);
            parent.transform.localScale = scale;
            Watch(Script(Body(Box("Box", V(1, 1, 0.5f), Vector3.one, default, parent), 1, false, true), "Carrier"), "place turn");
            Scenario($"parents/scenery_{name}", 1.5f, $"A ball falls on a box with no body under a plain parent that is {name}.");
            After(1.2f);
            parent = Thing("Parent", at, turned);
            parent.transform.localScale = scale;
            var floor = Box("Floor", V(0, 0), V(3, 1, 3), default, parent);
            var ball = Body(Ball("Ball", floor.transform.position + V(0.2f, 4, 0.1f), 0.25f));
            ball.GetComponent<Rigidbody>().constraints = RigidbodyConstraints.FreezePositionX | RigidbodyConstraints.FreezePositionZ | RigidbodyConstraints.FreezeRotation;
            Watch(ball, "place");
        }
        Scenario("parents/moving", 2, "A kinematic body under a parent that a script moves goes with it, and pushes a box.", Place(0.15f, 3), Turn(8, 3));
        Ground();
        var cart = Script(Thing("Cart", V(-3, 0.5f)), "Mover", "move", V(2, 0));
        Watch(Body(Box("Ram", V(0, 0), Vector3.one, default, cart), 1, false, true), "place");
        Watch(Body(Box("Box", V(0, 0.5f), Vector3.one)), "place");
        Scenario("parents/moving_body", 2, "A body with no gravity under a parent that a script moves: Unity takes it along.", Place(0.15f, 3));
        cart = Script(Thing("Cart", V(-3, 0.5f)), "Mover", "move", V(2, 0));
        Watch(Body(Box("Box", V(0, 0), Vector3.one, default, cart), 1, false), "place");
        Scenario("parents/turning", 2, "A kinematic body under a parent that a script turns: a gate's wing.", Place(0.15f, 3), Turn(8, 3));
        cart = Script(Thing("Gate"), "Mover", "turn", V(0, 90, 0));
        Watch(Body(Box("Wing", V(2, 0), V(2, 2, 0.3f), default, cart), 1, false, true), "place turn");
        Scenario("parents/on_kinematic", 2, "A kinematic body under one that MovePosition moves, as a turret on a tank.", Place(0.15f, 3), Turn(8, 3));
        cart = Script(Body(Box("Tank", V(0, 0), Vector3.one), 1, false, true), "Carrier", "turn", V(0, 45, 0));
        Watch(Body(Box("Turret", V(0, 1), V(0.5f, 0.5f, 1), default, cart), 1, false, true), "place turn");
        Scenario("parents/moving_trigger", 2, "A trigger with a kinematic body under a parent that a script moves reaches a ball.", Count(3), Word(3));
        cart = Script(Thing("Cart", V(-3, 0)), "Mover", "move", V(2, 0));
        Watch(Script(Body(Trigger(Box("Zone", V(0, 0), Vector3.one, default, cart)), 1, false, true), "Listener"), "cameIn wentOut said");
        Body(Ball("Ball", V(-1, 0)), 1, false);
        Scenario("parents/moving_scenery", 3, "A floor with no body under a parent that a script lifts carries a ball up.", Place(0.15f, 3));
        var lift = Script(Thing("Lift"), "Mover", "move", V(0, 1));
        Box("Floor", V(0, 0), V(3, 1, 3), default, lift);
        Watch(Body(Ball("Ball", V(0, 1))), "place");
    }

    void Prefabs()
    {
        Scenario("prefabs/plain", 2, "Three instances of a prefab, each at its place, fall.", Place(0.15f, 3), Turn(4, 3));
        Ground();
        var crate = Prefab(Body(Box("Crate", V(0, 0), Vector3.one)));
        for (var i = 0; i < 3; i++) Watch(Instance(crate, "Crate" + i, V(i * 2, 1 + i), V(0, i * 30, 0)), "place turn");
        Scenario("prefabs/overrides", 2, "Instances of a prefab whose mass, gravity, scale and size are overridden, on ice.", Place(0.15f, 3), Turn(8, 3));
        Of(Ground(), Made("Ice", 0, 0, null, PhysicsMaterialCombine.Minimum));
        crate = Prefab(Script(Body(Box("Crate", V(0, 0), Vector3.one)), "Pusher", "force", V(5, 0, 0), "how", 1));
        Watch(Instance(crate, "Same", V(0, 3)), "place");
        var heavy = Instance(crate, "Heavy", V(0, 3, 4));
        Set(heavy, "Rigidbody", "mass", 5f);
        Watch(heavy, "place");
        var floats = Instance(crate, "Floats", V(0, 3, 8));
        Set(floats, "Rigidbody", "useGravity", false);
        Watch(floats, "place");
        var big = Instance(crate, "Big", V(0, 3, 12));
        big.transform.localScale = V(2, 2, 2);
        Watch(big, "place size");
        var wide = Instance(crate, "Wide", V(0, 3, 16));
        Set(wide, "BoxCollider", "size", V(1, 3, 1));
        Watch(wide, "place");
        Scenario("prefabs/nested", 2, "A prefab with an instance of another in it, whose place there is overridden.", Place(0.15f, 3), Turn(8, 3));
        Ground();
        var wheel = Prefab(Ball("Wheel", V(0, 0), 0.5f));
        var cart = Body(Box("Cart", V(0, 0), V(3, 0.4f, 1)));
        var fitted = Instance(wheel, "Left", V(-1.2f, -0.4f), default, cart);
        fitted.transform.localScale = V(1.5f, 1.5f, 1.5f);
        Instance(wheel, "Right", V(1.2f, -0.4f), default, cart);
        cart.GetComponent<Rigidbody>().constraints = RigidbodyConstraints.FreezeRotation;
        var made = Prefab(cart);
        Watch(Instance(made, "First", V(0, 3)), "place turn");
        Watch(Instance(made, "Second", V(0, 3, 4), V(0, 90, 0)), "place turn");
        Scenario("prefabs/added_and_removed", 2, "An instance with a collider more, and one with its part turned off.", Place(0.15f, 3), Turn(6, 3));
        Ground();
        var body = Body(Box("Crate", V(0, 0), Vector3.one));
        body.GetComponent<Rigidbody>().constraints = RigidbodyConstraints.FreezeRotation;
        Box("Foot", V(0, -1), V(0.5f, 1, 0.5f), default, body);
        crate = Prefab(body);
        Watch(Instance(crate, "Same", V(0, 4)), "place");
        var more = Instance(crate, "More", V(0, 4, 4));
        more.AddComponent<BoxCollider>().center = V(0, -2);
        Watch(more, "place");
        var less = Instance(crate, "Less", V(0, 4, 8));
        less.transform.GetChild(0).gameObject.SetActive(false);
        Watch(less, "place");
        Scenario("prefabs/under_plain", 2, "An instance under a plain parent that is turned and scaled, pushed along +x.", Place(0.1f, 3), Turn(6, 3));
        var parent = Thing("Parent", V(1, 2, 3), V(0, 90));
        parent.transform.localScale = V(2, 2, 2);
        crate = Prefab(Script(Body(Box("Crate", V(0, 0), Vector3.one), 1, false), "Pusher", "force", V(5, 0, 0), "how", 1));
        Watch(Instance(crate, "Crate1", V(1, 0, 0), V(0, 45, 0), parent), "place turn size");
        Scenario("prefabs/made", 2, "A script makes instances of a prefab by Instantiate, at places and turned.", Number(0.15f, 3), Count(1));
        Ground();
        crate = Prefab(Script(Body(Box("Crate", V(0, 0), Vector3.one)), "Named"));
        Script(Thing("Maker"), "Maker", "prefab", crate);
        Watch(GameObject.Find("Maker"), "made first second third");
    }

    /// <summary>Two slopes that meet in a valley at x = 0, y = 0 and rise to 1 at x = -2 and 2: a mesh with a bottom at -1.</summary>
    static GameObject Valley(string name, bool convex) => Shape(name, V(0, 0), new[] {
        V(-2, 1, -2), V(0, 0, -2), V(2, 1, -2), V(-2, 1, 2), V(0, 0, 2), V(2, 1, 2), V(-2, -1, -2), V(2, -1, -2), V(-2, -1, 2), V(2, -1, 2) },
        new[] { 0, 3, 4, 0, 4, 1, 1, 4, 5, 1, 5, 2, 6, 7, 9, 6, 9, 8, 0, 6, 8, 0, 8, 3, 2, 5, 9, 2, 9, 7, 0, 1, 6, 1, 7, 6, 1, 2, 7, 3, 8, 4, 4, 8, 9, 4, 9, 5 }, convex);
}
