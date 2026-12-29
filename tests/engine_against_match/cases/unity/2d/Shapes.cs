// 2D colliders of each kind, at each scale, alone and as parts of a body, and what plain parents do to them
using EngineAgainstMatch;
using UnityEngine;

public class Shapes2D : Cases2D
{
    // A ball let fall on what `make` makes shows where its surface is, once it lies there
    void Probed(string name, string says, System.Action make, Vector3 from)
    {
        Scenario(name, 2, says);
        After(1.5f);
        make();
        var ball = Body(Ball("Ball", from, 0.25f));
        ball.GetComponent<Rigidbody2D>().constraints = RigidbodyConstraints2D.FreezePositionX | RigidbodyConstraints2D.FreezeRotation;
        Watch(ball, "place");
    }

    protected override void Make()
    {
        Kinds();
        Scaled();
        Compounds();
        Parents();
        Prefabs();
    }

    void Kinds()
    {
        Probed("kinds/box", "A ball falls on a box with an Offset.", () => Box("Shape", V(0, 0), P(2, 1)).GetComponent<BoxCollider2D>().offset = P(0.5f, 0.3f), V(1.2f, 3));
        Probed("kinds/box_rounded", "A ball falls on a box with an Edge Radius of 0.3.", () => Box("Shape", V(0, 0), P(1, 0.5f)).GetComponent<BoxCollider2D>().edgeRadius = 0.3f, V(0.6f, 3));
        Probed("kinds/circle", "A ball falls beside the top of a circle.", () => Ball("Shape", V(0, 0), 1).GetComponent<CircleCollider2D>().offset = P(0.2f, 0.3f), V(0.6f, 3));
        foreach (var way in new[] { CapsuleDirection2D.Vertical, CapsuleDirection2D.Horizontal })
            Probed($"kinds/capsule_{way.ToString().ToLower()}", $"A ball falls on a {way} capsule.", () => Capsule("Shape", V(0, 0), P(2, 1)).GetComponent<CapsuleCollider2D>().direction = way, V(0.5f, 3));
        Probed("kinds/polygon", "A ball falls into a star between two of its points.", () => Polygon("Shape", V(0, 0), Star), V(0.35f, 3));
        Probed("kinds/polygon_hole", "A ball starts in the hole of a polygon of two paths and falls to the hole's floor.", () => Polygon("Shape", V(0, 0), new[] { P(-2, -2), P(2, -2), P(2, 2), P(-2, 2) }, new[] { P(-1, -1), P(1, -1), P(1, 1), P(-1, 1) }), V(0, 0.5f));
        Probed("kinds/polygon_backwards", "A polygon whose path goes the other way round.", () => Polygon("Shape", V(0, 0), new[] { P(-1, 1), P(1, 0), P(1, -1), P(-1, -1) }), V(0, 3));
        Probed("kinds/edge", "A ball falls on an edge of three points.", () => Edge("Shape", V(0, 0), P(-2, 1), P(0, 0), P(2, 1)), V(0.8f, 3));
        Probed("kinds/edge_radius", "A ball falls on an edge with an Edge Radius of 0.2.", () => Edge("Shape", V(0, 0), P(-2, 0), P(2, 0)).GetComponent<EdgeCollider2D>().edgeRadius = 0.2f, V(0.8f, 3));
        Probed("kinds/disabled", "A ball falls through a collider that is off.", () => Box("Shape", V(0, 0), P(2, 1)).GetComponent<Collider2D>().enabled = false, V(0, 3));
        Probed("kinds/composite", "A ball falls on a CompositeCollider2D of two boxes.", () =>
        {
            var whole = Body(Thing("Shape"), 1, 0, RigidbodyType2D.Static);
            whole.AddComponent<CompositeCollider2D>().geometryType = CompositeCollider2D.GeometryType.Polygons;
            foreach (var x in new[] { -0.5f, 0.5f }) Box("Part" + (x > 0), V(x, x), Vector2.one, 0, whole).GetComponent<BoxCollider2D>().compositeOperation = Collider2D.CompositeOperation.Merge;
        }, V(0.6f, 3));
    }

    void Scaled()
    {
        foreach (var (name, scale) in new[] { ("even", V(2, 2, 2)), ("uneven", V(3, 0.5f, 1)), ("mirrored", V(-1.5f, 1.5f, 1)), ("upside_down", V(1, -1, 1)) })
        {
            Probed($"scaled/box_{name}", $"A ball falls on a box with an Offset whose object is scaled {scale}.", () =>
            {
                var its = Box("Shape", V(0, 0), Vector2.one);
                its.GetComponent<BoxCollider2D>().offset = P(0.3f, 0.4f);
                its.transform.localScale = scale;
            }, V(0.3f, 4));
            Probed($"scaled/circle_{name}", $"A ball falls on a circle scaled {scale}: Unity takes the larger.", () => Ball("Shape", V(0, 0)).transform.localScale = scale, V(0.2f, 4));
            Probed($"scaled/capsule_{name}", $"A ball falls on a capsule scaled {scale}.", () => Capsule("Shape", V(0, 0), P(1, 2)).transform.localScale = scale, V(0.2f, 5));
            Probed($"scaled/polygon_{name}", $"A ball falls on a star scaled {scale}.", () => Polygon("Shape", V(0, 0), Star).transform.localScale = scale, V(0.35f, 5));
            Probed($"scaled/edge_{name}", $"A ball falls on an edge scaled {scale}.", () => Edge("Shape", V(0, 0), P(-2, 1), P(0, 0), P(2, 0.4f)).transform.localScale = scale, V(0.6f, 5));
        }
        Scenario("scaled/turned_child", 2, "A box turned 45 degrees under a parent scaled (3, 1), which skews it.");
        After(1.5f);
        var parent = Thing("Parent");
        parent.transform.localScale = V(3, 1, 1);
        Box("Shape", V(0, 0), Vector2.one, 45, parent);
        var ball = Body(Ball("Ball", V(0.4f, 4), 0.25f));
        ball.GetComponent<Rigidbody2D>().constraints = RigidbodyConstraints2D.FreezePositionX | RigidbodyConstraints2D.FreezeRotation;
        Watch(ball, "place");
        Scenario("scaled/body", 2, "A body scaled (2, 0.5) lands.", Soft);
        Ground();
        var scaled = Body(Box("Box", V(0, 2), Vector2.one));
        scaled.transform.localScale = V(2, 0.5f, 1);
        Watch(scaled, "place turn size");
        Scenario("scaled/body_grows", 2, "A script scales a ball on a floor up.", Place(0.25f, 8));
        Ground();
        Watch(Script(Body(Ball("Ball", V(0, 0.52f))), "Scaler", "to", V(2, 2, 2), "when", 8), "place size");
    }

    void Compounds()
    {
        Scenario("compounds/hammer", 4, "A hammer, its head a child, falls and lies down.", Place(0.2f, 6), Turn(10, 6));
        Ground();
        var hammer = Body(Box("Hammer", V(0, 2), P(0.2f, 2), 10), 2);
        Box("Head", V(0, 1), P(1, 0.4f), 0, hammer);
        Watch(hammer, "place turn");
        Scenario("compounds/spins", 2, "A body with a part to one side is hit at its own place: it turns about its center of mass.", Turn(6), Place(0.06f));
        var odd = Body(Box("Body", V(0, 0), Vector2.one), 2, 0);
        Box("Part", V(1.5f, 0), Vector2.one, 0, odd);
        Watch(Script(odd, "RelativePusher2D", "hit", P(0, 3), "at", P(0, 0)), "place turn");
        Scenario("compounds/part_off", 2, "A body with a part whose object is off falls past what would stop it.", Soft);
        Box("Ledge", V(1.5f, 0), Vector2.one);
        Ground(-3);
        var body = Body(Box("Body", V(0, 2), Vector2.one));
        Box("Part", V(1.5f, 0), Vector2.one, 0, body).SetActive(false);
        Watch(body, "place turn");
        Scenario("compounds/part_turned_off", 2, "A script turns off the part a body hangs by.", Place(0.1f, 3));
        Box("Ledge", V(1.5f, 0), Vector2.one);
        body = Body(Box("Body", V(0, 1.1f), Vector2.one));
        body.GetComponent<Rigidbody2D>().constraints = RigidbodyConstraints2D.FreezeRotation;
        var part = Box("Part", V(1.5f, 0), Vector2.one, 0, body);
        Watch(Script(body, "Ender2D", "target", part, "how", 1), "place");
        Scenario("compounds/body_in_body", 2, "A body under another body's object: each falls by itself.", Soft);
        Ground();
        var above = Body(Box("Above", V(0, 4), Vector2.one));
        Watch(above, "place");
        Watch(Body(Box("Under", V(3, 0), Vector2.one, 0, above)), "place");
        Scenario("compounds/kinematic_child", 2, "A kinematic body under a body that falls.", Soft);
        Ground();
        above = Body(Box("Above", V(0, 4), Vector2.one));
        Watch(above, "place");
        Watch(Kinematic(Box("Under", V(3, 0), Vector2.one, 0, above)), "place");
    }

    void Parents()
    {
        foreach (var (name, at, turned, scale) in new[] {
            ("moved", V(2, 1), 0, V(1, 1, 1)), ("turned", V(0, 0), 90, V(1, 1, 1)), ("scaled", V(1, 0), 0, V(2, 2, 2)), ("mirrored", V(1, 0), 0, V(-1, 1, 1)), ("uneven", V(0, 0), 0, V(2, 0.5f, 1)), ("all", V(1, 2, 3), 30, V(1.5f, 1.5f, 1.5f)) })
        {
            GameObject Parent()
            {
                var made = Thing("Parent", at, V(0, 0, turned));
                made.transform.localScale = scale;
                return made;
            }
            Scenario($"parents/pushed_{name}", 1.5f, $"A box turned 20 degrees under a plain parent that is {name} is pushed along +x and turned.", Turn(5), Place(0.06f));
            Watch(Script(Body(Box("Box", V(1, 1), Vector2.one, 20, Parent()), 1, 0), "Pusher2D", "force", P(3, 0), "torque", 0.3f, "how", 1), "place turn");
            Scenario($"parents/carried_{name}", 2, $"A kinematic body under a plain parent that is {name} is moved by MovePosition.");
            Watch(Script(Kinematic(Box("Box", V(1, 1), Vector2.one, 0, Parent())), "Carrier2D"), "place turn");
            Scenario($"parents/scenery_{name}", 2, $"A ball falls on a box with no body under a plain parent that is {name}.");
            After(1.5f);
            var floor = Box("Floor", V(0, 0), P(3, 1), 0, Parent());
            var ball = Body(Ball("Ball", floor.transform.position + V(0.2f, 5), 0.25f));
            ball.GetComponent<Rigidbody2D>().constraints = RigidbodyConstraints2D.FreezePositionX | RigidbodyConstraints2D.FreezeRotation;
            Watch(ball, "place");
        }
        Scenario("parents/moving", 2, "A kinematic body under a parent that a script moves.", Place(0.15f, 3));
        var cart = Script(Thing("Cart", V(-3, 0)), "Mover", "move", V(2, 0));
        Watch(Kinematic(Box("Ram", V(0, 0), Vector2.one, 0, cart)), "place");
        Scenario("parents/moving_scenery", 2, "A floor with no body under a parent that a script lifts carries a ball up.", Place(0.15f, 3));
        var lift = Script(Thing("Lift"), "Mover", "move", V(0, 1));
        Box("Floor", V(0, 0), P(3, 1), 0, lift);
        Watch(Body(Ball("Ball", V(0, 1.02f))), "place");
        Scenario("parents/moving_trigger", 2, "A trigger with a kinematic body under a parent that a script moves reaches a ball.", Count(3), Word(3));
        cart = Script(Thing("Cart", V(-3, 0)), "Mover", "move", V(2, 0));
        Watch(Script(Kinematic(Trigger(Box("Zone", V(0, 0), Vector2.one, 0, cart))), "Listener2D"), "cameIn wentOut said");
        Body(Ball("Ball", V(-1, 0)), 1, 0);
    }

    void Prefabs()
    {
        Scenario("prefabs/overrides", 2, "Instances of a prefab whose mass, Gravity Scale, scale, size and material are overridden.", Place(0.2f, 3), Turn(8, 3));
        Of(Ground(), Ice);
        var crate = Prefab(Script(Of(Body(Box("Crate", V(0, 0), Vector2.one)), Ice), "Pusher2D", "force", P(2, 0), "how", 1));
        Watch(Instance(crate, "Same", V(0, 3)), "place");
        var heavy = Instance(crate, "Heavy", V(-4, 3));
        Set(heavy, "Rigidbody2D", "mass", 5f);
        Watch(heavy, "place");
        var up = Instance(crate, "Up", V(-8, 3));
        Set(up, "Rigidbody2D", "gravityScale", -0.5f);
        Watch(up, "place");
        var big = Instance(crate, "Big", V(9, 3));
        big.transform.localScale = V(2, 2, 2);
        Watch(big, "place size");
        var wide = Instance(crate, "Wide", V(-12, 3), V(0, 0, 90));
        Set(wide, "BoxCollider2D", "size", P(1, 2));
        Watch(wide, "place turn");
        Scenario("prefabs/nested", 2, "A prefab with two instances of another in it, one scaled, under a plain turned parent.", Place(0.2f, 4), Turn(8, 4));
        Ground();
        var wheel = Prefab(Ball("Wheel", V(0, 0), 0.5f));
        var cart = Body(Box("Cart", V(0, 0), P(3, 0.4f)));
        Instance(wheel, "Left", V(-1.2f, -0.4f), default, cart).transform.localScale = V(1.5f, 1.5f, 1);
        Instance(wheel, "Right", V(1.2f, -0.4f), default, cart);
        cart.GetComponent<Rigidbody2D>().constraints = RigidbodyConstraints2D.FreezeRotation;
        var made = Prefab(cart);
        Watch(Instance(made, "First", V(-3, 3)), "place turn");
        Watch(Instance(made, "Second", V(3, 0), V(0, 0, 20), Thing("Parent", V(0, 4), V(0, 0, -20))), "place turn");
    }
}
