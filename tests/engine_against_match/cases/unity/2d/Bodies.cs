// 2D bodies: how they fall, bounce, slide, turn and are pushed, and the platformer's characters
using EngineAgainstMatch;
using UnityEngine;

public class Bodies2D : Cases2D
{
    protected override void Make()
    {
        Falls();
        Materials();
        Pairs();
        Damping();
        Masses();
        Pushed();
        Sent();
        Told();
        Characters();
    }

    void Falls()
    {
        Scenario("falls/ball", 2, "A ball falls 3 m onto a floor.", Soft);
        Ground();
        Watch(Body(Ball("Body", V(0, 3))), "place");
        Scenario("falls/box", 2, "A box falls 2 m onto a floor.", Soft);
        Ground();
        Watch(Body(Box("Body", V(0, 2.5f), Vector2.one)), "place turn");
        Scenario("falls/box_turned", 4, "A box falls on a corner, tips over and lies flat.", Place(0.15f, 5), Turn(8, 5));
        Ground();
        Watch(Body(Box("Body", V(0, 1.5f), P(1, 0.4f), 30)), "place turn");
        Scenario("falls/stack", 4, "Three boxes stand on one another: Unity's keep 2 cm between them.", Place(0.08f));
        Ground();
        for (var i = 0; i < 3; i++) Watch(Body(Box("Box" + i, V(0, 0.52f + i * 1.02f), Vector2.one)), "place turn");
        Scenario("falls/long", 3, "A ball falls 40 m.", Place(0.5f, 2));
        Ground(-40);
        Watch(Body(Ball("Body", V(0, 0))), "place");
        Scenario("falls/scaled_gravity", 2, "Balls with a Gravity Scale of 0.5, 3 and -1.", Place(0.2f));
        Watch(Body(Ball("Slow", V(0, 0)), 1, 0.5f), "place");
        Watch(Body(Ball("Fast", V(3, 0)), 1, 3), "place");
        Watch(Body(Ball("Up", V(6, 0)), 1, -1), "place");
        Scenario("falls/off_a_ledge", 2, "A ball rolls off a ledge.", Place(0.1f, 3));
        Ground();
        Box("Ledge", V(-2, 1), P(4, 2));
        Watch(Script(Body(Ball("Body", V(-1, 2.5f))), "Spinner2D", "speed", P(6, 0)), "place");
        foreach (var how in new[] { CollisionDetectionMode2D.Discrete, CollisionDetectionMode2D.Continuous })
        {
            Scenario($"falls/thin_wall_{how.ToString().ToLower()}", 1, $"A ball of 10 cm at 60 m/s meets a wall 5 cm thick, its Collision Detection {how}.", Place(0.15f, 2));
            Box("Wall", V(10.3f, 0), P(0.05f, 4));
            var fast = Body(Ball("Body", V(0, 0), 0.1f), 1, 0);
            fast.GetComponent<Rigidbody2D>().collisionDetectionMode = how;
            Watch(Script(fast, "Spinner2D", "speed", P(60, 0)), "place");
        }
        Scenario("falls/keeps_z", 1, "A ball at z = 5 falls, and keeps its z.");
        Watch(Body(Ball("Body", V(0, 3, 5))), "place");
    }

    void Materials()
    {
        foreach (var percent in new[] { 0, 40, 80, 100 })
        {
            Scenario($"materials/bounce_{percent}", 3, $"A ball with a Bounciness of {percent / 100f} falls 2 m on a floor with no material.", Place(0.4f, 4));
            Ground();
            Watch(Of(Body(Ball("Ball", V(0, 2.5f))), Made("Bouncy", 0.4f, percent / 100f)), "place");
        }
        foreach (var (name, says, radius, speed, spin, seconds, number) in new[] {
            ("thrown_at_rough_floor", "A ball thrown at a floor they rub on bounces twice, slowed and turned by each", 0.5f, P(16, -3), 0f, 1.5f, 250f),
            ("thrown_fast_at_rough_floor", "A ball of 25 cm at 30 m/s bounces, and turns as fast as it may the way the floor drags it", 0.25f, P(28, -10), 0f, 1.2f, 900f),
            ("thrown_with_backspin", "A ball thrown with a backspin of 1100 degrees a second bounces back", 0.5f, P(3, -4), 1100f, 1.5f, 120f) })
        {
            Scenario("materials/" + name, seconds, says + ".", Place(0.3f, 2), Number(number, 2));
            var rough = Made("Rough", 0.4f, 0.6f);
            Of(Ground(), rough);
            Watch(Script(Script(Of(Body(Ball("Ball", V(0, 1.5f), radius)), rough), "BodyReader2D"), "Spinner2D", "speed", speed, "spin", spin, "when", 2), "place spin");
        }
        Scenario("materials/bounce_slow", 2, "A ball with a Bounciness of 1 falls 4 cm, under Unity's Bounce Threshold of 1 m/s.", Place(0.03f, 2));
        Ground();
        Watch(Of(Body(Ball("Ball", V(0, 0.54f))), Made("Bouncy", 0.4f, 1)), "place");
        Scenario("materials/bounce_walls", 4, "A ball flies between four walls, a Bounciness of 1 and no friction.", Place(0.5f, 5));
        foreach (var (name, at, size) in new[] { ("Left", V(-3.5f, 0), P(1, 8)), ("Right", V(3.5f, 0), P(1, 8)), ("Top", V(0, 3.5f), P(8, 1)), ("Low", V(0, -3.5f), P(8, 1)) }) Box(name, at, size);
        Watch(Script(Of(Body(Ball("Ball", V(0, 0), 0.25f), 1, 0), Made("Bouncy", 0, 1)), "Spinner2D", "speed", P(5, 3)), "place");
        foreach (var percent in new[] { 0, 10, 40, 100 })
        {
            Scenario($"materials/friction_{percent}", 3, $"A box slides at 5 m/s on a floor, both with a Friction of {percent / 100f}.", Place(0.12f, 2), Turn(6, 2));
            var skid = Made("Skid", percent / 100f);
            Of(Ground(), skid);
            Watch(Script(Of(Body(Box("Box", V(0, 0.27f), P(1.5f, 0.5f))), skid), "Spinner2D", "speed", P(5, 0)), "place turn");
        }
        Scenario("materials/friction_two", 3, "A box with a Friction of 0.9 slides on a floor of 0.1.", Place(0.12f, 2), Turn(6, 2));
        Of(Ground(), Made("Floor", 0.1f));
        Watch(Script(Of(Body(Box("Box", V(0, 0.52f), Vector2.one)), Made("Skid", 0.9f)), "Spinner2D", "speed", P(5, 0)), "place");
        Scenario("materials/friction_none", 3, "A box slides at 5 m/s on a floor, neither with a material.", Place(0.12f, 2), Turn(6, 2));
        Ground();
        Watch(Script(Body(Box("Box", V(0, 0.52f), Vector2.one)), "Spinner2D", "speed", P(5, 0)), "place");
        Scenario("materials/of_the_body", 3, "A box whose material is its Rigidbody2D's.", Place(0.12f, 2), Turn(6, 2));
        Ground();
        var box = Script(Body(Box("Box", V(0, 0.52f), Vector2.one)), "Spinner2D", "speed", P(5, 0));
        box.GetComponent<Rigidbody2D>().sharedMaterial = Ice;
        Watch(box, "place");
        foreach (var degrees in new[] { 10, 20, 30, 45 })
        {
            Scenario($"materials/ramp_{degrees}", 2.5f, $"A box is let go on a ramp of {degrees} degrees, neither with a material: 0.4 holds it up to 21.8.", Place(0.15f, 3), Turn(4, 3));
            Ramp(degrees);
            Watch(Body(Box("Box", Quaternion.Euler(0, 0, degrees) * V(15, 0.27f), P(1, 0.5f), degrees)), "place turn");
            Scenario($"materials/rolls_{degrees}", 2.5f, $"A ball rolls down a ramp of {degrees} degrees.", Place(0.2f, 3));
            Ramp(degrees);
            Watch(Body(Ball("Ball", Quaternion.Euler(0, 0, degrees) * V(15, 0.51f))), "place");
        }
        Scenario("materials/combine", 3, "A box whose Friction Combine is Minimum and of 0, on a floor with no material.", Place(0.12f, 2), Turn(6, 2));
        Ground();
        var least = Made("Least", 0);
        least.frictionCombine = PhysicsMaterialCombine2D.Minimum;
        Watch(Script(Of(Body(Box("Box", V(0, 0.52f), Vector2.one)), least), "Spinner2D", "speed", P(5, 0)), "place");
        Scenario("materials/bounce_average", 2, "A ball of a Bounciness of 0.8 whose Bounce Combine is Average.", Place(0.15f, 3));
        Ground();
        var average = Made("Average", 0.4f, 0.8f);
        average.bounceCombine = PhysicsMaterialCombine2D.Average;
        Watch(Of(Body(Ball("Ball", V(0, 2.5f))), average), "place");
    }

    // Every pair of materials by how they combine, and none: what slides or falls has one, and six floors have the others
    void Pairs()
    {
        var ways = new PhysicsMaterialCombine2D?[] { null, PhysicsMaterialCombine2D.Average, PhysicsMaterialCombine2D.Mean, PhysicsMaterialCombine2D.Multiply, PhysicsMaterialCombine2D.Minimum, PhysicsMaterialCombine2D.Maximum };
        PhysicsMaterial2D Mixed(string name, float friction, float bounce, PhysicsMaterialCombine2D frictions, PhysicsMaterialCombine2D bounces)
        {
            var made = Made(name, friction, bounce);
            made.frictionCombine = frictions;
            made.bounceCombine = bounces;
            return made;
        }
        foreach (var its in ways)
        {
            var called = its?.ToString() ?? "None";
            Scenario($"materials/slides_pairs_{called.ToLower()}", 2.5f, $"Boxes with a Friction of 0.8 and a Friction Combine of {called} slide at 5 m/s on floors of 0.2 with each and with no material.", Place(0.12f, 2), Turn(6, 2));
            for (var i = 0; i < ways.Length; i++)
            {
                var name = "On" + (ways[i]?.ToString() ?? "None");
                var floor = Box("Floor" + name, V(0, -0.5f - 5 * i), P(40, 1));
                if (ways[i] is { } how) Of(floor, Mixed("Floor" + name, 0.2f, 0, how, PhysicsMaterialCombine2D.Maximum));
                var box = Body(Box(name, V(0, 0.27f - 5 * i), P(1.5f, 0.5f)));
                if (its is { } way) Of(box, Mixed("Skid", 0.8f, 0, way, PhysicsMaterialCombine2D.Maximum));
                Watch(Script(box, "Spinner2D", "speed", P(5, 0)), "place");
            }
            Scenario($"materials/bounces_pairs_{called.ToLower()}", 2, $"Balls with a Bounciness of 0.8 and a Bounce Combine of {called} fall on floors of 0.4 with each and with no material.", Place(0.15f, 3));
            for (var i = 0; i < ways.Length; i++)
            {
                var name = "On" + (ways[i]?.ToString() ?? "None");
                var floor = Box("Floor" + name, V(3 * i, -0.5f), P(2, 1));
                if (ways[i] is { } how) Of(floor, Mixed("Floor" + name, 0.4f, 0.4f, PhysicsMaterialCombine2D.Mean, how));
                var ball = Body(Ball(name, V(3 * i, 2.5f)));
                if (its is { } way) Of(ball, Mixed("Bouncy", 0.4f, 0.8f, PhysicsMaterialCombine2D.Mean, way));
                Watch(ball, "place");
            }
        }
    }

    void Damping()
    {
        foreach (var tenth in new[] { 0, 10, 50 })
        {
            Scenario($"damping/linear_{tenth}", 2, $"A ball with a Linear Damping of {tenth / 10f} falls.", Place(0.2f));
            var it = Body(Ball("Ball", V(0, 0)));
            it.GetComponent<Rigidbody2D>().linearDamping = tenth / 10f;
            Watch(it, "place");
            Scenario($"damping/angular_{tenth}", 2, $"A box with an Angular Damping of {tenth / 10f} spins.", Turn(6));
            it = Body(Box("Box", V(0, 0), Vector2.one), 1, 0);
            it.GetComponent<Rigidbody2D>().angularDamping = tenth / 10f;
            Watch(Script(it, "Spinner2D", "spin", 200f), "turn");
        }
        Scenario("damping/very_high", 1, "A ball with a Linear Damping of 60 flies.", Place(0.05f));
        var stuck = Body(Ball("Ball", V(0, 0)), 1, 0);
        stuck.GetComponent<Rigidbody2D>().linearDamping = 60;
        Watch(Script(stuck, "Spinner2D", "speed", P(20, 0)), "place");
        Scenario("damping/spins_fast", 1, "A box spins at 1500 degrees a second.", Turn(20));
        Watch(Script(Body(Box("Box", V(0, 0), Vector2.one), 1, 0), "Spinner2D", "spin", 1500f), "turn");
        Scenario("damping/spins_faster", 1, "A box spins at 4000 degrees a second, 80 a step: a new project's Max Rotation Speed is 360 a step.");
        After(0.04f);
        Watch(Script(Script(Body(Box("Box", V(0, 0), Vector2.one), 1, 0), "BodyReader2D"), "Spinner2D", "spin", 4000f, "when", 2), "spin");
    }

    void Masses()
    {
        foreach (var (a, b) in new[] { (1, 1), (1, 10), (10, 1) })
        {
            Scenario($"masses/hit_{a}_{b}", 1.5f, $"A bouncing ball of {a} kg at 5 m/s hits one of {b} kg that's at rest.", Place(0.15f, 2));
            var bouncy = Made("Bouncy", 0, 1);
            Watch(Script(Of(Body(Ball("First", V(-2, 0)), a, 0), bouncy), "Spinner2D", "speed", P(5, 0)), "place");
            Watch(Of(Body(Ball("Second", V(0, 0)), b, 0), bouncy), "place");
        }
        Scenario("masses/auto", 1.5f, "A body of Use Auto Mass, of two boxes whose Density is 2 and 0.5, is hit at its side.", Turn(6), Place(0.06f), Number(0.05f));
        var body = Body(Box("Body", V(0, 0), Vector2.one), 1, 0);
        body.GetComponent<BoxCollider2D>().density = 2;
        var more = body.AddComponent<BoxCollider2D>();
        more.offset = P(1.5f, 0);
        more.density = 0.5f;
        body.GetComponent<Rigidbody2D>().useAutoMass = true;
        Watch(Script(Script(body, "RelativePusher2D", "hit", P(0, 3), "at", P(1, 0)), "BodyReader2D"), "place turn mass inertia center");
        Scenario("masses/of_a_polygon", 1.5f, "A star is hit at its tip: its center and inertia.", Turn(6), Place(0.06f), Number(0.05f));
        Watch(Script(Script(Body(Polygon("Star", V(0, 0), Star), 2, 0), "RelativePusher2D", "hit", P(1, 0), "at", P(0, 1)), "BodyReader2D"), "place turn mass inertia center");
        Scenario("masses/pushes_a_row", 2, "A box pushed each tick pushes two others along an icy floor.", Place(0.2f, 3), Turn(6, 3));
        Of(Ground(), Ice);
        Watch(Script(Body(Box("Pusher", V(-2, 0.52f), Vector2.one), 5), "Pusher2D", "force", P(20, 0), "from", 1, "until", 100), "place");
        Watch(Body(Box("First", V(0, 0.52f), Vector2.one)), "place");
        Watch(Body(Box("Second", V(1.5f, 0.52f), Vector2.one)), "place");
    }

    void Pushed()
    {
        foreach (var how in new[] { 0, 1 })
        {
            var name = how == 0 ? "force" : "impulse";
            Scenario($"pushed/{name}", 1.5f, $"A box of 2 kg is given an AddForce and AddTorque of {name}, once.", Turn(5), Number(2));
            Watch(Script(Body(Box("Box", V(0, 0), Vector2.one), 2, 0), "Pusher2D", "force", how == 0 ? P(100, 50) : P(2, 1), "torque", how == 0 ? 20f : 0.4f, "how", how), "place turn speed spin");
            Scenario($"pushed/{name}_held", 1, $"A falling box of 2 kg is given it for ten ticks.", Place(0.1f), Number(0.1f));
            Watch(Script(Body(Box("Box", V(0, 0), Vector2.one), 2), "Pusher2D", "force", how == 0 ? P(20, 40) : P(0.4f, 0.8f), "how", how, "until", 19), "place speed");
        }
        Scenario("pushed/relative", 1.5f, "A box turned 90 degrees is pushed along its own axis, and at its corner.", Turn(6), Place(0.06f));
        Watch(Script(Body(Box("Box", V(0, 0), Vector2.one, 90), 1, 0), "RelativePusher2D", "relative", P(2, 0), "hit", P(1, 0), "at", P(0.3f, 0.4f)), "place turn");
        foreach (var (name, how) in new[] { ("x", RigidbodyConstraints2D.FreezePositionX), ("y", RigidbodyConstraints2D.FreezePositionY), ("rotation", RigidbodyConstraints2D.FreezeRotation), ("all", RigidbodyConstraints2D.FreezeAll) })
        {
            Scenario($"pushed/frozen_{name}", 1.5f, $"A box is pushed and turned once, its Constraints {how}.", Turn(5), Place(0.05f));
            var it = Body(Box("Box", V(0, 0), Vector2.one), 1, 0);
            it.GetComponent<Rigidbody2D>().constraints = how;
            Watch(Script(it, "Pusher2D", "force", P(2, 1), "torque", 0.3f, "how", 1), "place turn");
        }
        Scenario("pushed/frozen_on_a_slope", 2, "A ball whose x is frozen falls on a ramp of 70 degrees.", Place(0.02f));
        After(1);
        Ramp(70);
        var held = Body(Ball("Ball", V(1, 6), 0.25f));
        held.GetComponent<Rigidbody2D>().constraints = RigidbodyConstraints2D.FreezePositionX | RigidbodyConstraints2D.FreezeRotation;
        Watch(held, "place");
        Scenario("pushed/fan", 2, "A trigger pushes up what is in it.", Place(0.3f, 3));
        Ground();
        Watch(Script(Trigger(Box("Fan", V(0, 2), P(2, 4))), "OtherPusher2D"), "met");
        Watch(Body(Ball("Ball", V(0, 1))), "place");
        Scenario("pushed/jump_pad", 2, "A ball rolls over a jump pad.", Place(0.2f, 3), Count(2));
        Ground();
        Watch(Script(Trigger(Box("Pad", V(0, 0.1f), P(1, 0.2f))), "OtherPusher2D", "push", P(0, 0), "kick", P(0, 6)), "met");
        Watch(Script(Body(Ball("Ball", V(-3, 0.5f))), "Spinner2D", "speed", P(3, 0)), "place");
    }

    void Sent()
    {
        Scenario("sent/move_position", 4, "A kinematic platform goes there and back by MovePosition.");
        Watch(Script(Kinematic(Box("Platform", V(0, 0), P(3, 0.5f))), "Carrier2D"), "place");
        Scenario("sent/move_rotation", 3, "A kinematic platform turns by MoveRotation, past a full turn.");
        Watch(Script(Kinematic(Box("Platform", V(0, 0), P(3, 0.5f))), "Carrier2D", "way", P(0, 0), "turn", 200f), "turn");
        Scenario("sent/carries", 4, "A box rides a platform that goes there and back.", Place(0.15f, 3), Turn(6, 3));
        Watch(Script(Kinematic(Box("Platform", V(0, 0), P(3, 0.5f))), "Carrier2D"), "place");
        Watch(Body(Box("Rider", V(0, 0.42f), P(1, 0.3f))), "place");
        Scenario("sent/lifts", 4, "A box rides a lift up and down.", Place(0.1f, 3), Turn(6, 3));
        Watch(Script(Kinematic(Box("Lift", V(0, 0), P(3, 0.5f))), "Carrier2D", "way", P(0, 3)), "place");
        Watch(Body(Box("Rider", V(0, 0.77f), Vector2.one)), "place");
        Scenario("sent/no_body_lifts", 3, "A lift with no body, moved by transform.Translate, carries a box up.", Place(0.12f, 2), Turn(6, 3));
        Watch(Script(Box("Lift", V(0, 0), P(3, 0.5f)), "Mover", "move", V(0, 1)), "place");
        Watch(Body(Box("Rider", V(0, 0.77f), Vector2.one)), "place");
        Scenario("sent/no_body_pushes", 2, "A wall with no body, moved by transform.Translate, pushes a box.", Place(0.15f, 3), Turn(6, 3));
        Ground();
        Watch(Script(Box("Pusher", V(-3, 1.1f), P(1, 2)), "Mover", "move", V(2, 0)), "place");
        Watch(Body(Box("Box", V(0, 0.52f), Vector2.one)), "place");
        Scenario("sent/dynamic", 2, "A dynamic body with no gravity is moved by MovePosition each tick, as a top-down hero, into a wall.", Place(0.06f, 3), Turn(4, 3));
        Wall(3);
        Watch(Script(Body(Ball("Hero", V(0, 0)), 1, 0), "TopDown2D"), "place turn");
        Scenario("sent/kinematic_velocity", 1, "A kinematic body is given a linearVelocity: Unity's 2D moves it by it.");
        Watch(Script(Kinematic(Box("Box", V(0, 0), Vector2.one)), "Spinner2D", "speed", P(2, 0), "spin", 90f), "place turn");
        Scenario("sent/moved_by_transform", 2, "A dynamic body on a floor is moved by transform.Translate.", Place(0.1f, 2));
        Ground();
        Watch(Script(Body(Box("Box", V(0, 0.52f), Vector2.one)), "Mover", "move", V(2, 0)), "place");
        Scenario("sent/moved_into_a_wall", 2, "A dynamic body is moved by transform.Translate into a wall.", Place(0.2f, 3), Turn(10, 3));
        Ground();
        Wall(2);
        Watch(Script(Body(Box("Box", V(0, 0.52f), Vector2.one)), "Mover", "move", V(3, 0)), "place");
        Scenario("sent/moved_against_a_wall", 3, "A hero with no gravity is moved by transform.Translate against a wall 20 cm thick, at 5 m/s.", Place(0.2f, 3), Turn(10, 3));
        Box("Wall", V(2, 0), P(0.2f, 4));
        Watch(Script(Body(Ball("Hero", V(0, 0), 0.4f), 1, 0), "Mover", "move", V(5, 0)), "place");
    }

    void Told()
    {
        for (var how = 0; how < 4; how++)
        {
            Scenario($"told/teleported_{how}", 2, $"A falling ball is put elsewhere, way {how} of Teleporter2D.", Place(0.1f, 2), Number(0.1f, 2), Turn(4, 2));
            Ground();
            Watch(Script(Body(Ball("Ball", V(0, 5))), "Teleporter2D", "to", P(3, 4), "how", how), "place turn told bodyAt");
            Scenario($"told/teleported_kinematic_{how}", 1, $"A kinematic box is put elsewhere, way {how} of Teleporter2D.");
            Watch(Script(Kinematic(Box("Box", V(0, 0), Vector2.one)), "Teleporter2D", "to", P(3, 4), "how", how, "when", 10), "place turn told bodyAt");
        }
        foreach (var (name, says, values) in new[] {
            ("kinematic", "becomes Kinematic, and Dynamic again", new object[] { "kinematic", true }), ("static", "becomes Static, and Dynamic again", new object[] { "still", true }),
            ("not_simulated", "isn't simulated for a while", new object[] { "out_", true }), ("frozen", "is frozen, and let go", new object[] { "freeze", true }),
            ("mass_and_drag", "is given a mass and a damping", new object[] { "mass", 5f, "drag", 3f }), ("gravity", "is given a Gravity Scale of -1", new object[] { "falls", -1f }) })
        {
            Scenario($"told/{name}", 2, $"A falling ball {says}.", Place(0.15f, 2));
            Watch(Script(Body(Ball("Ball", V(0, 5))), "Switcher2D", values), "place");
        }
        Scenario("told/values", 1, "What a body of two boxes says of itself.", Number(0.1f, 2));
        var it = Body(Box("Body", V(1, 2), Vector2.one, 30), 2.5f, 0);
        Box("Part", V(2, 0), Vector2.one, 0, it);
        Watch(Script(Script(it, "BodyReader2D"), "Spinner2D", "speed", P(1, 2), "spin", 20f, "when", 10), "at speed center worldCenter pointSpeed mass drag falls");
        Scenario("told/values_at_once", 1, "The same, given its speed in the first tick.", Number(0.1f, 2));
        it = Body(Box("Body", V(1, 2), Vector2.one, 30), 2.5f, 0);
        Box("Part", V(2, 0), Vector2.one, 0, it);
        Watch(Script(it, "Lopsided2D", "push", P(1, 2), "turn", 20f), "place speed spin center worldCenter pointSpeed mass");
        string[] lopsided = { "as_made", "collider_off", "child_off", "larger", "woken", "hinged" };
        for (int how = 0; how < lopsided.Length; how++)
        {
            Scenario("lopsided/" + lopsided[how], 1.2f, "A body of two boxes, whose weight isn't about its middle, goes and turns: " + new[] { "nothing else", "one is off for a while", "its child is off for a while",
                "one is larger for a while", "it's off for a while, and goes and turns anew", "it's on a hinge" }[how] + ".", Number(0.1f, 2), Place(0.1f, 2), Turn(4, 2));
            it = Body(Box("Body", V(0, 2), Vector2.one, 30), 2.5f, 0);
            var part = Box("Part", V(1, 2), Vector2.one, 0, it);
            if (how == 5) it.AddComponent<HingeJoint2D>();
            // (An object goes off a tick later in the match, and a hinge's spin is as near as its solver has it: so slowly that
            // either is little)
            float slowly = how == 2 || how >= 4 ? 0.3f : 1;
            Watch(Script(it, "Lopsided2D", "push", P(1, 2) * slowly, "turn", 150 * slowly, "part", part, "how", how), "place turn speed spin center");
            if (how == 4) Script(Thing("Waker"), "Waker2D", "body", it, "push", P(0.6f, 0), "turn", -60f);
        }
        Scenario("told/rotation", 3, "What a body's rotation says as it turns past 360.", Number(6));
        Watch(Script(Script(Body(Box("Box", V(0, 0), Vector2.one), 1, 0), "BodyReader2D"), "Spinner2D", "spin", 200f), "turned");
        Scenario("told/sleeps", 3, "A box lands and falls asleep.", Flag(15));
        Ground();
        Watch(Script(Body(Box("Box", V(0, 0.6f), Vector2.one)), "BodyReader2D"), "asleep");
    }

    void Characters()
    {
        // Feet on a floor with a friction, a body that can't turn
        GameObject Hero(Vector3 at, params object[] values)
        {
            var hero = Body(Capsule("Hero", at, P(0.8f, 1)));
            hero.GetComponent<Rigidbody2D>().constraints = RigidbodyConstraints2D.FreezeRotation;
            return Watch(Script(Of(hero, Made("Slippery", 0)), "Runner2D", values), "place grounded");
        }
        Scenario("characters/jumps", 2, "A platformer's hero runs and jumps.", Place(0.15f, 2), Flag(2));
        After(0.2f);
        Ground();
        Hero(V(-3, 0.52f), "ground", 1 << Enemy);
        Layer(GameObject.Find("Ground"), Enemy);
        Scenario("characters/meets_itself", 1, "The hero's OverlapCircle has no mask: it finds the hero itself.", Place(0.15f, 2), Flag(2));
        After(0.2f);
        Hero(V(-3, 0.52f));
        Scenario("characters/wall", 2, "The hero runs into a wall and pushes at it as it falls.", Place(0.1f, 3), Flag(3));
        After(0.2f);
        Layer(Ground(), Enemy);
        Layer(Wall(0), Enemy);
        Hero(V(-3, 0.52f), "ground", 1 << Enemy, "jumpAt", 25);
        Scenario("characters/tiles", 2, "The hero runs over a floor of boxes a meter wide.", Place(0.06f, 2), Flag(2));
        After(0.2f);
        Tiles();
        Hero(V(-3, 0.52f), "ground", 1 << Enemy, "jumpAt", -1);
        Scenario("characters/tiles_slow", 2, "...at 2 m/s.", Place(0.06f, 2), Flag(2));
        After(0.2f);
        Tiles();
        Hero(V(-3, 0.52f), "ground", 1 << Enemy, "jumpAt", -1, "speed", 2f);
        Scenario("characters/tiles_box", 2, "A hero whose collider is a box runs over them.", Place(0.06f, 2), Flag(2));
        After(0.2f);
        Tiles();
        var square = Body(Box("Hero", V(-3, 0.52f), P(0.8f, 1)));
        square.GetComponent<Rigidbody2D>().constraints = RigidbodyConstraints2D.FreezeRotation;
        Watch(Script(Of(square, Made("Slippery", 0)), "Runner2D", "ground", 1 << Enemy, "jumpAt", -1), "place grounded");
        Scenario("characters/tiles_ball", 2, "A ball rolls over them at 5 m/s.", Place(0.06f, 2));
        After(0.2f);
        Tiles();
        Watch(Script(Body(Ball("Ball", V(-3, 0.52f))), "Spinner2D", "speed", P(5, 0)), "place");
        foreach (var whole in new[] { false, true })
        {
            Scenario($"characters/tilemap{(whole ? "_composite" : "")}", 2, $"The hero runs over a tilemap's tiles{(whole ? ", of a CompositeCollider2D" : "")}.", Place(0.06f, 2), Flag(2));
            After(0.2f);
            Layer(Tilemap(whole), Enemy);
            Hero(V(-3, 0.52f), "ground", 1 << Enemy, "jumpAt", -1);
        }
        Scenario("characters/slope", 2, "The hero runs up a slope and stops on it.", Place(0.15f, 3), Flag(3));
        After(0.2f);
        Layer(Ground(), Enemy);
        Layer(Ramp(25), Enemy);
        Hero(V(-3, 0.52f), "ground", 1 << Enemy, "jumpAt", -1, "stopAt", 60);
        Scenario("characters/one_way", 2.5f, "The hero jumps up through a one-way platform and lands on it.", Place(0.15f, 3), Flag(3));
        After(0.2f);
        Layer(Ground(), Enemy);
        OneWay(V(0, 1.4f));
        Hero(V(0, 0.52f), "ground", 1 << Enemy, "speed", 0f, "jump", 8f);
        Scenario("characters/one_way_side", 2, "A ball flies at a one-way platform's side.", Place(0.1f, 3));
        OneWay(V(3, 0));
        Watch(Script(Body(Ball("Ball", V(0, 0), 0.3f), 1, 0), "Spinner2D", "speed", P(4, 0)), "place");
        Scenario("characters/one_way_dropped", 2.5f, "A box drops through a one-way platform by IgnoreCollision.", Place(0.15f, 3));
        Ground();
        var platform = OneWay(V(0, 2));
        Watch(Script(Body(Box("Box", V(0, 2.7f), Vector2.one)), "Dropper2D", "platform", platform), "place");
        Scenario("characters/flips", 1, "A character is turned round by a scale of -1, with a hand turned 20 degrees.");
        var body = Box("Body", V(1, 0), Vector2.one);
        var hand = Thing("Hand", V(0.5f, 0.2f), V(0, 0, 20), body);
        Watch(hand, "place turn size");
        Watch(Script(body, "Flipper2D", "hand", hand), "handAt handRight");
        Scenario("characters/flips_with_sword", 1.5f, "The same with a body, whose child's box then meets a ball on its other side.", Place(0.1f, 3));
        body = Kinematic(Box("Body", V(0, 0), Vector2.one));
        hand = Box("Sword", V(1.2f, 0), P(1, 0.2f), 30, body);
        Watch(Script(body, "Flipper2D", "hand", hand), "handAt handRight");
        Watch(Body(Ball("Left", V(-1.3f, 2), 0.2f)), "place");
        Watch(Body(Ball("Right", V(1.3f, 2), 0.2f)), "place");
        Scenario("characters/patrols", 5, "An enemy walks a ledge and turns round at its ends.", Place(0.25f, 4), Count(4));
        After(0.2f);
        Box("Ledge", V(0, -0.5f), P(6, 1));
        var enemy = Body(Box("Enemy", V(0, 0.52f), Vector2.one));
        enemy.GetComponent<Rigidbody2D>().constraints = RigidbodyConstraints2D.FreezeRotation;
        Watch(Script(Of(enemy, Ice), "Patroller2D", "wait", 3), "place turns");
        Scenario("characters/patrols_at_once", 2, "The same, whose first ray is in the first tick: that one meets nothing in the match.", Place(0.25f, 4), Count(4));
        Box("Ledge", V(0, -0.5f), P(6, 1));
        enemy = Body(Box("Enemy", V(0, 0.52f), Vector2.one));
        enemy.GetComponent<Rigidbody2D>().constraints = RigidbodyConstraints2D.FreezeRotation;
        Watch(Script(Of(enemy, Ice), "Patroller2D"), "place turns");
        Scenario("characters/area_effector", 2, "A ball in an AreaEffector2D's wind.", Place(0.15f, 2));
        var wind = Trigger(Box("Wind", V(0, 0), P(10, 4)));
        wind.GetComponent<BoxCollider2D>().usedByEffector = true;
        var area = wind.AddComponent<AreaEffector2D>();
        area.forceAngle = 0;
        area.forceMagnitude = 5;
        Watch(Body(Ball("Ball", V(-3, 0)), 1, 0), "place");
        Scenario("characters/surface_effector", 2, "A box on a SurfaceEffector2D's belt.", Place(0.15f, 2));
        var belt = Ground();
        belt.GetComponent<BoxCollider2D>().usedByEffector = true;
        belt.AddComponent<SurfaceEffector2D>().speed = 3;
        Watch(Body(Box("Box", V(0, 0.52f), Vector2.one)), "place");
        Scenario("characters/constant_force", 2, "A box with a ConstantForce2D pushes a ball.", Place(0.1f, 2));
        var pushed = Body(Box("Box", V(0, 0), Vector2.one), 1, 0);
        pushed.AddComponent<ConstantForce2D>().force = P(1, 0);
        Watch(Body(Ball("Ball", V(1.5f, 0)), 1, 0), "place");
    }

    static void Tiles()
    {
        for (var i = 0; i < 12; i++) Layer(Box("Tile" + i, V(i - 4, -0.5f), Vector2.one), Enemy);
    }

    // A floor of a tilemap's tiles, each a cell of its grid
    static GameObject Tilemap(bool whole)
    {
        var grid = Thing("Grid");
        grid.AddComponent<Grid>();
        var tiles = Thing("Tiles", default, default, grid);
        var map = tiles.AddComponent<UnityEngine.Tilemaps.Tilemap>();
        var tile = Saved(ScriptableObject.CreateInstance<UnityEngine.Tilemaps.Tile>(), "Tile");
        tile.colliderType = UnityEngine.Tilemaps.Tile.ColliderType.Grid;
        UnityEditor.EditorUtility.SetDirty(tile);
        for (var x = -5; x < 9; x++) map.SetTile(new Vector3Int(x, -1, 0), tile);
        var its = tiles.AddComponent<UnityEngine.Tilemaps.TilemapCollider2D>();
        if (!whole) return tiles;
        its.compositeOperation = Collider2D.CompositeOperation.Merge;
        tiles.AddComponent<Rigidbody2D>().bodyType = RigidbodyType2D.Static;
        tiles.AddComponent<CompositeCollider2D>().geometryType = CompositeCollider2D.GeometryType.Polygons;
        return tiles;
    }

    static GameObject OneWay(Vector3 at)
    {
        var platform = Layer(Box("Platform", at, P(4, 0.4f)), Enemy);
        platform.GetComponent<BoxCollider2D>().usedByEffector = true;
        platform.AddComponent<PlatformEffector2D>().surfaceArc = 170;
        return platform;
    }
}
