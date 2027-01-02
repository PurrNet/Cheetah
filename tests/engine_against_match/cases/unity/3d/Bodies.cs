// Rigid bodies: how they fall, bounce, slide, turn and are pushed
using EngineAgainstMatch;
using UnityEngine;
using static UnityEngine.PhysicsMaterialCombine;

public class Bodies3D : Cases3D
{
    protected override void Make()
    {
        Falls();
        Bounces();
        Slides();
        Pairs();
        Damping();
        Tops();
        Masses();
        Frozen();
        Pushed();
        Kinematic();
        Told();
    }

    void Falls()
    {
        Scenario("falls/ball", 2, "A ball of 1 kg falls 3 m onto a floor.", Soft);
        Ground();
        Watch(Body(Ball("Body", V(0, 3))), "place turn");
        Scenario("falls/box", 2, "A box falls 2 m onto a floor.", Soft);
        Ground();
        Watch(Body(Box("Body", V(0, 2.5f), Vector3.one)), "place turn");
        Scenario("falls/box_turned", 4, "A box falls on an edge, tips over and lies flat.", Place(0.15f, 5), Turn(8, 5));
        Ground();
        Watch(Body(Box("Body", V(0, 1.5f), V(1, 0.4f, 1), V(0, 0, 30))), "place turn");
        Scenario("falls/capsule_tips", 4, "A capsule that leans falls over and lies down.", Place(0.15f, 5), Turn(8, 5));
        Ground();
        Watch(Body(Capsule("Body", V(0, 1.1f), 0.4f, 1.8f, V(0, 0, 15))), "place");
        Scenario("falls/stack", 4, "Three boxes stand on one another.");
        Ground();
        for (var i = 0; i < 3; i++) Watch(Body(Box("Box" + i, V(0, 0.5f + i), Vector3.one)), "place turn");
        Scenario("falls/long", 3, "A ball falls 40 m, with nothing under it for most of it.", Place(0.5f, 2));
        Ground(-40);
        Watch(Body(Ball("Body", V(0, 0))), "place");
        Scenario("falls/off_a_ledge", 2, "A ball rolls off a ledge and falls beside it.", Place(0.1f, 3), Turn(8, 3));
        Ground();
        Box("Ledge", V(-2, 1), V(4, 2, 4));
        Watch(Script(Body(Ball("Body", V(-1, 2.5f))), "Spinner", "speed", V(6, 0)), "place");
        Scenario("falls/on_terrain", 3, "A ball falls on a terrain's hill and rolls down it.", Place(0.2f, 5));
        Hill();
        Watch(Body(Ball("Body", V(2, 5))), "place");
        Scenario("falls/on_mesh", 2, "A box falls on a floor that's a mesh of two triangles.", Soft);
        Quad("Ground", 10);
        Watch(Body(Box("Body", V(0, 2.5f), Vector3.one)), "place turn");
        Scenario("falls/thin_wall", 1.5f, "A ball of 10 cm at 60 m/s meets a wall 5 cm thick, its Collision Detection Continuous.", Place(0.15f, 2));
        Box("Wall", V(10, 0), V(0.05f, 4, 4));
        var fast = Body(Ball("Body", V(0, 0), 0.1f), 1, false);
        fast.GetComponent<Rigidbody>().collisionDetectionMode = CollisionDetectionMode.Continuous;
        Watch(Script(fast, "Spinner", "speed", V(60, 0)), "place");
        Scenario("falls/interpolated", 2, "A ball whose Interpolate is Interpolate falls 2 m.", Soft);
        Ground();
        var smooth = Body(Ball("Body", V(0, 2.5f)));
        smooth.GetComponent<Rigidbody>().interpolation = RigidbodyInterpolation.Interpolate;
        Watch(smooth, "place");
    }

    void Bounces()
    {
        foreach (var percent in new[] { 30, 50, 80, 100 })
        {
            Scenario($"bounces/ball_{percent}", 3, $"A ball falls 2 m on a floor, both with a Bounciness of {percent / 100f}.", Place(0.35f, 4));
            var made = Made("Bouncy", 0.6f, percent / 100f);
            Of(Ground(), made);
            Watch(Of(Body(Ball("Ball", V(0, 2.5f))), made), "place");
        }
        foreach (var how in new[] { Average, Minimum, Multiply, Maximum })
        {
            Scenario($"bounces/combine_{how.ToString().ToLower()}", 2, $"A ball with a Bounciness of 0.8 falls on a floor of 0.4, their Bounce Combine {how}.", Place(0.15f, 3));
            Of(Ground(), Made("Floor", 0.6f, 0.4f, null, Average, how));
            Watch(Of(Body(Ball("Ball", V(0, 2.5f))), Made("Bouncy", 0.6f, 0.8f, null, Average, how)), "place");
        }
        Scenario("bounces/one_material", 2, "A ball with a Bounciness of 0.8 falls on a floor with no material.", Place(0.15f, 3));
        Ground();
        Watch(Of(Body(Ball("Ball", V(0, 2.5f))), Made("Bouncy", 0.6f, 0.8f)), "place");
        Scenario("bounces/maximum_on_one", 2, "A ball with a Bounciness of 0.8 and a Bounce Combine of Maximum falls on a floor with no material.", Place(0.15f, 3));
        Ground();
        Watch(Of(Body(Ball("Ball", V(0, 2.5f))), Made("Bouncy", 0.6f, 0.8f, null, Average, Maximum)), "place");
        Scenario("bounces/slow", 2, "A ball with a Bounciness of 1 falls 15 cm, slower than Unity's Bounce Threshold of 2 m/s.", Place(0.05f, 2));
        var all = Made("Bouncy", 0.6f, 1);
        Of(Ground(), all);
        Watch(Of(Body(Ball("Ball", V(0, 0.65f))), all), "place");
        Scenario("bounces/wall", 2, "A ball flies at a wall and comes back.", Place(0.15f, 3));
        var most = Made("Bouncy", 0, 1);
        Of(Wall(4), most);
        Watch(Script(Of(Body(Ball("Ball", V(0, 1)), 1, false), most), "Spinner", "speed", V(8, 0, 2)), "place");
        // PhysX turns a ball by where the tick that finds it in the floor has it, so by up to a fifth less or more
        foreach (var (name, says, radius, speed, spin, seconds, number) in new[] {
            ("thrown_at_rough_floor", "A ball thrown at a floor they rub on bounces twice, slowed and turned by each", 0.5f, V(16, -3), 0f, 1.5f, 4f),
            ("thrown_fast_at_rough_floor", "A ball of 25 cm at 30 m/s bounces, and turns as fast as it may the way the floor drags it", 0.25f, V(28, -10), 0f, 1.2f, 15f),
            ("thrown_with_backspin", "A ball thrown with a backspin of 20 radians a second bounces back", 0.5f, V(3, -4), 20f, 1.5f, 2f) })
        {
            Scenario("bounces/" + name, seconds, says + ".", Place(0.3f, 2), Number(number, 2));
            var rough = Made("Rough", 0.4f, 0.6f);
            Of(Ground(), rough);
            Watch(Script(Script(Of(Body(Ball("Ball", V(0, 1.5f), radius)), rough), "BodyReader"), "Spinner", "speed", speed, "spin", V(0, 0, spin), "when", 2), "place spin");
        }
    }

    // Every pair of materials by how they combine, and none: what slides or falls has one, and five floors side by side have
    // the others. What slides is a ball that can't turn, as Unity's default friction brakes a box's face twice
    void Pairs()
    {
        var ways = new PhysicsMaterialCombine?[] { null, Average, Minimum, Multiply, Maximum };
        foreach (var its in ways)
        {
            var called = its?.ToString() ?? "None";
            Scenario($"slides/pairs_{called.ToLower()}", 2.5f, $"Balls that can't turn, their friction 0.8 and Friction Combine {called}, slide at 5 m/s on floors of 0.2 with each and with no material.", Place(0.1f, 2));
            for (var i = 0; i < ways.Length; i++)
            {
                var name = "On" + (ways[i]?.ToString() ?? "None");
                var floor = Box("Floor" + name, V(0, -0.5f, 3 * i), V(40, 1, 2));
                if (ways[i] is { } how) Of(floor, Made("Floor" + name, 0.2f, 0, null, how));
                var ball = Body(Ball(name, V(0, 0.5f, 3 * i)));
                ball.GetComponent<Rigidbody>().constraints = RigidbodyConstraints.FreezeRotation;
                if (its is { } way) Of(ball, Made("Skid", 0.8f, 0, null, way));
                Watch(Script(ball, "Spinner", "speed", V(5, 0)), "place");
            }
            Scenario($"bounces/pairs_{called.ToLower()}", 2, $"Balls with a Bounciness of 0.8 and a Bounce Combine of {called} fall on floors of 0.4 with each and with no material.", Place(0.15f, 3));
            for (var i = 0; i < ways.Length; i++)
            {
                var name = "On" + (ways[i]?.ToString() ?? "None");
                var floor = Box("Floor" + name, V(3 * i, -0.5f), V(2, 1, 2));
                if (ways[i] is { } how) Of(floor, Made("Floor" + name, 0.6f, 0.4f, null, Average, how));
                var ball = Body(Ball(name, V(3 * i, 2.5f)));
                if (its is { } way) Of(ball, Made("Bouncy", 0.6f, 0.8f, null, Average, way));
                Watch(ball, "place");
            }
        }
    }

    void Slides()
    {
        foreach (var percent in new[] { 0, 10, 30, 60, 100 })
        {
            Scenario($"slides/friction_{percent}", 3, $"A box slides at 5 m/s on a floor, both with a friction of {percent / 100f}.", Place(0.1f, 2), Turn(4, 2));
            var made = Made("Skid", percent / 100f);
            Of(Ground(), made);
            Watch(Script(Of(Body(Box("Box", V(0, 0.5f), V(1, 1, 1))), made), "Spinner", "speed", V(5, 0)), "place");
        }
        foreach (var how in new[] { Average, Minimum, Multiply, Maximum })
        {
            Scenario($"slides/combine_{how.ToString().ToLower()}", 3, $"A box with a friction of 0.8 slides on a floor of 0.2, their Friction Combine {how}.", Place(0.1f, 2), Turn(4, 2));
            Of(Ground(), Made("Floor", 0.2f, 0, null, how));
            Watch(Script(Of(Body(Box("Box", V(0, 0.5f), V(1, 1, 1))), Made("Skid", 0.8f, 0, null, how)), "Spinner", "speed", V(5, 0)), "place");
        }
        Scenario("slides/no_material", 3, "A box slides at 5 m/s on a floor, neither with a material.", Place(0.1f, 2), Turn(4, 2));
        Ground();
        Watch(Script(Body(Box("Box", V(0, 0.5f), Vector3.one)), "Spinner", "speed", V(5, 0)), "place");
        Scenario("slides/ice_on_one", 3, "A box of ice, its friction 0 and its Friction Combine Minimum, slides on a floor with no material.", Place(0.1f, 2), Turn(4, 2));
        Ground();
        Watch(Script(Of(Body(Box("Box", V(0, 0.5f), Vector3.one)), Made("Ice", 0, 0, null, Minimum)), "Spinner", "speed", V(5, 0)), "place");
        foreach (var degrees in new[] { 10, 20, 25, 35, 45 })
        {
            Scenario($"slides/ramp_{degrees}", 2.5f, $"A box is let go on a ramp of {degrees} degrees, neither with a material.", Place(0.12f, 3), Turn(6, 3));
            Ramp(degrees);
            var turn = Quaternion.Euler(0, 0, degrees);
            Watch(Body(Box("Box", turn * V(15, 0.25f), V(1, 0.5f, 1), V(0, 0, degrees))), "place turn");
        }
        Scenario("slides/static_friction", 3, "A box is let go on a ramp of 25 degrees, its Static Friction 1 and its Dynamic Friction 0.1.", Place(0.1f, 2));
        var still = Made("Still", 0.1f, 0, 1);
        Of(Ramp(25), still);
        Watch(Of(Body(Box("Box", Quaternion.Euler(0, 0, 25) * V(15, 0.25f), V(1, 0.5f, 1), V(0, 0, 25))), still), "place");
        foreach (var degrees in new[] { 10, 30 })
        {
            Scenario($"slides/ball_rolls_{degrees}", 2.5f, $"A ball rolls down a ramp of {degrees} degrees.", Place(0.15f, 3));
            Ramp(degrees);
            Watch(Body(Ball("Ball", Quaternion.Euler(0, 0, degrees) * V(15, 0.5f))), "place");
        }
        Scenario("slides/ball_on_flat", 3, "A ball rolls on a floor from 4 m/s: nothing slows it but its Angular Damping.", Place(0.15f, 3));
        Ground();
        Watch(Script(Body(Ball("Ball", V(0, 0.5f))), "Spinner", "speed", V(4, 0)), "place");
        Scenario("slides/conveyor", 2, "A box lies on a floor that a script gives a speed each tick, kinematic.", Place(0.1f, 2));
        Watch(Script(Body(Box("Belt", V(0, -0.5f), V(40, 1, 4)), 1, false), "Spinner", "speed", V(0, 0)), "place");
        GameObject.Find("Belt").GetComponent<Rigidbody>().isKinematic = true;
        Watch(Body(Box("Box", V(0, 0.5f), Vector3.one)), "place");
    }

    void Damping()
    {
        foreach (var tenth in new[] { 0, 5, 20, 50 })
        {
            Scenario($"damping/linear_{tenth}", 2, $"A ball with a Linear Damping of {tenth / 10f} falls with nothing under it.", Place(0.5f, 1));
            var it = Body(Ball("Ball", V(0, 0)));
            it.GetComponent<Rigidbody>().linearDamping = tenth / 10f;
            Watch(it, "place");
            Scenario($"damping/angular_{tenth}", 2, $"A box with an Angular Damping of {tenth / 10f} spins in the air.", Turn(8, 1));
            it = Body(Box("Box", V(0, 0), Vector3.one), 1, false);
            it.GetComponent<Rigidbody>().angularDamping = tenth / 10f;
            Watch(Script(it, "Spinner", "spin", V(0, 5, 0)), "turn");
        }
        Scenario("damping/very_high", 1, "A ball with a Linear Damping of 60 flies: Unity stops it in a tick.", Place(0.05f, 1));
        var stuck = Body(Ball("Ball", V(0, 0)), 1, false);
        stuck.GetComponent<Rigidbody>().linearDamping = 60;
        Watch(Script(stuck, "Spinner", "speed", V(20, 0)), "place");
        Scenario("damping/spins_fast", 2, "A box is given a spin of 20 radians a second: a new project's Max Angular Speed is 50.", Turn(6, 1), Number(0.1f));
        Watch(Script(Script(Body(Box("Box", V(0, 0), Vector3.one), 1, false), "BodyReader"), "Spinner", "spin", V(0, 20, 0), "when", 2), "turn spin");
    }

    void Tops()
    {
        Scenario("tops/given", 1, "A box is given a spin of 80 radians a second: a new project's Default Max Angular Speed is 50.");
        After(0.04f); // Whether one script reads the spin another sets in the same step is Unity's order of the two
        Watch(Script(Script(Body(Box("Box", V(0, 0), Vector3.one), 1, false), "BodyReader"), "Spinner", "spin", V(0, 80, 0), "when", 2), "spin");
        Scenario("tops/own", 1.5f, "A box spins as fast as its own maxAngularVelocity of 65 lets it, set as it plays, and then of 5.");
        Watch(Script(Body(Box("Box", V(0, 0), Vector3.one), 1, false), "TopSpin", "own", 65f, "when", 20, "next", 5f, "later", 40), "spin may project");
        Scenario("tops/none", 1, "A box whose maxAngularVelocity is 0 doesn't turn, whatever its script sets.");
        Watch(Script(Script(Body(Box("Box", V(0, 0), Vector3.one), 1, false), "TopSetter", "top", 0f), "TopSpin"), "turn spin may");
        Scenario("tops/default_changed", 1, "A script sets Physics.defaultMaxAngularSpeed to 20 as it plays: the box made after has it, and those there keep theirs.");
        Script(Thing("World"), "TopDefault", "standard", 20f, "when", 10);
        Watch(SlowTops3D.Maker(), "placedMay firstMay secondMay placedSpin firstSpin secondSpin");
        Scenario("tops/default_changed_twice", 1, "The same, with the default changed to 70 and again to 8 before the second box is made.");
        Script(Thing("World"), "TopDefault", "standard", 70f, "when", 3);
        Script(Thing("World again"), "TopDefault", "standard", 8f, "when", 12);
        Watch(SlowTops3D.Maker(), "placedMay firstMay secondMay placedSpin firstSpin secondSpin");
    }

    void Masses()
    {
        foreach (var (a, b) in new[] { (1, 1), (1, 10), (10, 1), (1, 100) })
        {
            Scenario($"masses/hit_{a}_{b}", 1.5f, $"A ball of {a} kg at 5 m/s hits one of {b} kg that's at rest.", Place(0.12f, 2));
            var bouncy = Made("Bouncy", 0, 1);
            Watch(Script(Of(Body(Ball("First", V(-2, 0)), a, false), bouncy), "Spinner", "speed", V(5, 0)), "place");
            Watch(Of(Body(Ball("Second", V(0, 0)), b, false), bouncy), "place");
        }
        Scenario("masses/hit_soft", 1.5f, "A ball at 5 m/s hits another with no material: they go on together.", Place(0.1f, 2));
        Watch(Script(Body(Ball("First", V(-2, 0)), 1, false), "Spinner", "speed", V(5, 0)), "place");
        Watch(Body(Ball("Second", V(0, 0)), 1, false), "place");
        Scenario("masses/heavy_on_light", 3, "A box of 50 kg stands on one of 1 kg.", Place(0.1f, 2));
        Ground();
        Watch(Body(Box("Light", V(0, 0.5f), Vector3.one), 1), "place");
        Watch(Body(Box("Heavy", V(0, 1.5f), Vector3.one), 50), "place");
        Scenario("masses/pushes_a_row", 2, "A box pushed each tick pushes two others along an icy floor.", Place(0.15f, 3), Turn(6, 3));
        Of(Ground(), Made("Ice", 0, 0, null, Minimum));
        Watch(Script(Body(Box("Pusher", V(-2, 0.5f), Vector3.one), 5), "Pusher", "force", V(20, 0), "from", 1, "until", 100), "place");
        Watch(Body(Box("First", V(0, 0.5f), Vector3.one)), "place");
        Watch(Body(Box("Second", V(1.5f, 0.5f), Vector3.one)), "place");
        Scenario("masses/center_low", 4, "A tall box leans 30 degrees, its center of mass set at its foot: it stands up again.", Place(0.15f, 5), Turn(8, 5));
        Ground();
        Watch(Script(Body(Box("Box", V(0, 1.2f), V(1, 2, 1), V(0, 0, 30))), "CenterSetter", "center", V(0, -0.95f)), "place turn");
        Scenario("masses/center_in_inspector", 4, "The same, its Automatic Center Of Mass off in the Inspector.", Place(0.15f, 5), Turn(8, 5));
        Ground();
        var low = Body(Box("Box", V(0, 1.2f), V(1, 2, 1), V(0, 0, 30)));
        low.GetComponent<Rigidbody>().automaticCenterOfMass = false;
        low.GetComponent<Rigidbody>().centerOfMass = V(0, -0.95f);
        Watch(low, "place turn");
    }

    void Frozen()
    {
        foreach (var (name, how) in new[] {
            ("x", RigidbodyConstraints.FreezePositionX), ("y", RigidbodyConstraints.FreezePositionY), ("rotation", RigidbodyConstraints.FreezeRotation),
            ("turn_y", RigidbodyConstraints.FreezeRotationY), ("upright", RigidbodyConstraints.FreezeRotationX | RigidbodyConstraints.FreezeRotationZ), ("all", RigidbodyConstraints.FreezeAll) })
        {
            Scenario($"frozen/{name}", 2, $"A box in the air is pushed and turned once, its Constraints {how}.", Turn(4));
            var it = Body(Box("Box", V(0, 0), V(1, 1, 1)), 1, false);
            it.GetComponent<Rigidbody>().constraints = how;
            Watch(Script(it, "Pusher", "force", V(2, 3, 1), "torque", V(0.2f, 0.3f, 0.1f), "how", 1), "place turn");
        }
        Scenario("frozen/pushed", 2, "A frozen box is hit by a ball, and stays.", Place(0.15f, 2));
        var held = Body(Box("Box", V(0, 0), Vector3.one), 1, false);
        held.GetComponent<Rigidbody>().constraints = RigidbodyConstraints.FreezeAll;
        Watch(held, "place turn");
        Watch(Script(Body(Ball("Ball", V(-3, 0)), 1, false), "Spinner", "speed", V(5, 0)), "place");
        Scenario("frozen/sideways", 2, "A box that may only go up and down is pushed from its side by another.", Place(0.2f, 2));
        Of(Ground(), Made("Ice", 0, 0, null, Minimum));
        held = Body(Box("Box", V(0, 0.5f), Vector3.one));
        held.GetComponent<Rigidbody>().constraints = RigidbodyConstraints.FreezePositionX | RigidbodyConstraints.FreezePositionZ | RigidbodyConstraints.FreezeRotation;
        Watch(held, "place turn");
        Watch(Script(Body(Box("Pusher", V(-2, 0.5f), Vector3.one), 5), "Pusher", "force", V(20, 0), "from", 1, "until", 100), "place");
    }

    void Pushed()
    {
        var modes = new[] { "force", "impulse", "acceleration", "velocity_change" };
        for (var how = 0; how < 4; how++)
        {
            Scenario($"pushed/{modes[how]}", 1.5f, $"A box of 2 kg in the air is given an AddForce and AddTorque of {modes[how]}, once.", Turn(4), Number(0.05f));
            var it = Body(Box("Box", V(0, 0), Vector3.one), 2, false);
            Watch(Script(it, "Pusher", "force", V(40, 20, 0) / (how % 2 == 1 ? 10 : 1), "torque", V(0, 20, 0) / (how % 2 == 1 ? 25 : 1), "how", how), "place turn speed spin");
            Scenario($"pushed/{modes[how]}_held", 1, $"A box of 2 kg that falls is given an AddForce of {modes[how]} for ten ticks.", Place(0.1f), Number(0.1f));
            it = Body(Box("Box", V(0, 0), Vector3.one), 2);
            Watch(Script(it, "Pusher", "force", V(20, 20, 0) / (how % 2 == 1 ? 10 : 1), "how", how, "until", 19), "place speed");
        }
        Scenario("pushed/relative", 1.5f, "A box turned 90 degrees is pushed along its own axes.", Turn(4));
        Watch(Script(Body(Box("Box", V(0, 0), Vector3.one, V(0, 90)), 1, false), "RelativePusher", "force", V(0, 0, 100), "torque", V(0, 0, 10)), "place turn");
        Scenario("pushed/at_a_point", 1.5f, "A box is hit at its corner, which turns it.", Turn(5));
        Watch(Script(Body(Box("Box", V(0, 0), Vector3.one), 1, false), "PointPusher", "force", V(3, 0), "at", V(0, 0.3f, 0.2f)), "place turn");
        Scenario("pushed/at_a_point_of_a_long_one", 1.5f, "A plank is hit near its end: its inertia isn't the same about each axis.", Turn(6));
        Watch(Script(Body(Box("Box", V(0, 0), V(4, 0.3f, 1), V(10, 20, 30)), 3, false), "PointPusher", "force", V(3, 5, 1), "at", V(1.5f, 0.4f, 0.2f)), "place turn");
        foreach (var up in new[] { 0, 2 })
        {
            Scenario($"pushed/explosion_{up}", 1.5f, $"An explosion with an upwards modifier of {up} among three bodies in the air, one out of its reach.", Place(0.05f), Turn(8));
            Watch(Script(Thing("Bomb", V(0, 0.2f)), "Exploder", "up", (float)up, "power", 8f), "met");
            Watch(Body(Box("Near", V(2, 0.5f), Vector3.one), 1, false), "place turn");
            Watch(Body(Ball("Far", V(0, 0.5f, 4)), 1, false), "place");
            Watch(Body(Ball("Out", V(-8, 0.5f)), 1, false), "place");
        }
        Scenario("pushed/fan", 2, "A trigger pushes up what is in it, as a fan does.", Place(0.4f, 3));
        Ground();
        Watch(Script(Trigger(Box("Fan", V(0, 2), V(2, 4, 2))), "OtherPusher"), "met");
        Watch(Body(Ball("Ball", V(0, 1))), "place");
        Scenario("pushed/jump_pad", 2, "A ball rolls over a jump pad, a trigger that kicks it up.", Place(0.2f, 3), Count(2));
        Ground();
        Watch(Script(Trigger(Box("Pad", V(0, 0.1f), V(1, 0.2f, 1))), "OtherPusher", "push", V(0, 0), "kick", V(0, 6, 0)), "met");
        Watch(Script(Body(Ball("Ball", V(-3, 0.5f))), "Spinner", "speed", V(3, 0)), "place");
        Scenario("pushed/attached", 2, "A pad kicks a body whose colliders are its children, by the collider's attachedRigidbody.", Place(0.15f, 3), Turn(10, 3));
        Ground();
        Watch(Script(Trigger(Box("Pad", V(0, 0.1f), V(1, 0.2f, 1))), "AttachedPusher"), "met");
        var body = Body(Thing("Body", V(0, 2)));
        Box("Part", V(0, 0), Vector3.one, default, body);
        Watch(body, "place");
        Scenario("pushed/jumps", 3, "A body that jumps where a ray finds the floor.", Place(0.12f, 2));
        After(0.1f);
        Ground();
        Watch(Script(Body(Ball("Ball", V(0, 0.5f))), "Jumper"), "place grounded jumps");
        Scenario("pushed/homing", 3, "A missile turns to its target and flies at it.", Place(0.15f, 2), Turn(5, 2));
        var goal = Thing("Goal", V(5, 3, 6));
        Watch(Script(Body(Capsule("Missile", V(0, 0), 0.1f, 0.6f), 1, false), "Chaser", "target", goal), "place turn");
        Scenario("pushed/gravity_changed", 2, "A script sets Physics.gravity as the match goes.");
        Script(Thing("World"), "GravitySetter");
        Watch(Body(Ball("Ball", V(0, 0))), "place");
    }

    void Kinematic()
    {
        Scenario("kinematic/move_position", 4, "A kinematic platform goes there and back by MovePosition.");
        Watch(Script(Body(Box("Platform", V(0, 0), V(3, 0.5f, 3)), 1, false, true), "Carrier"), "place");
        Scenario("kinematic/move_rotation", 3, "A kinematic platform turns by MoveRotation.");
        Watch(Script(Body(Box("Platform", V(0, 0), V(3, 0.5f, 3)), 1, false, true), "Carrier", "way", V(0, 0), "turn", V(0, 90, 0)), "place turn");
        Scenario("kinematic/carries", 4, "A box rides a kinematic platform that goes there and back.", Place(0.15f, 3), Turn(6, 3));
        Watch(Script(Body(Box("Platform", V(0, 0), V(3, 0.5f, 3)), 1, false, true), "Carrier"), "place");
        Watch(Body(Box("Rider", V(0, 0.4f), V(1, 0.3f, 1))), "place");
        Scenario("kinematic/lifts", 4, "A box rides a kinematic lift up and down.", Place(0.1f, 3), Turn(6, 3));
        Watch(Script(Body(Box("Lift", V(0, 0), V(3, 0.5f, 3)), 1, false, true), "Carrier", "way", V(0, 3)), "place");
        Watch(Body(Box("Rider", V(0, 0.75f), Vector3.one)), "place");
        Scenario("kinematic/turntable", 3, "A box rides near the edge of a platform that turns.", Place(0.2f, 3), Turn(10, 3));
        Watch(Script(Body(Box("Table", V(0, 0), V(4, 0.5f, 4)), 1, false, true), "Carrier", "way", V(0, 0), "turn", V(0, 60, 0)), "turn");
        Watch(Body(Box("Rider", V(1.2f, 0.4f), V(0.5f, 0.3f, 0.5f))), "place");
        Scenario("kinematic/pushes", 2, "A kinematic wall that moves pushes a box along.", Place(0.12f, 2), Turn(6, 3));
        Ground();
        Watch(Script(Body(Box("Pusher", V(-3, 1), V(1, 2, 3)), 1, false, true), "Carrier", "way", V(4, 0)), "place");
        Watch(Body(Box("Box", V(0, 0.5f), Vector3.one)), "place");
        Scenario("kinematic/by_transform", 2, "A kinematic body moved by transform.Translate pushes a box.", Place(0.12f, 2), Turn(6, 3));
        Ground();
        Watch(Script(Body(Box("Pusher", V(-3, 1), V(1, 2, 3)), 1, false, true), "Mover", "move", V(2, 0)), "place");
        Watch(Body(Box("Box", V(0, 0.5f), Vector3.one)), "place");
        Scenario("kinematic/no_body_moves", 2, "A collider with no body, moved by transform.Translate, pushes a box.", Place(0.12f, 2), Turn(6, 3));
        Ground();
        Watch(Script(Box("Pusher", V(-3, 1), V(1, 2, 3)), "Mover", "move", V(2, 0)), "place");
        Watch(Body(Box("Box", V(0, 0.5f), Vector3.one)), "place");
        Scenario("kinematic/no_body_lifts", 3, "A lift with no body, moved by transform.Translate, carries a box up.", Place(0.12f, 2), Turn(6, 3));
        Watch(Script(Box("Lift", V(0, 0), V(3, 0.5f, 3)), "Mover", "move", V(0, 1)), "place");
        Watch(Body(Box("Rider", V(0, 0.75f), Vector3.one)), "place");
        Scenario("kinematic/velocity_set", 1, "A kinematic body is given a linearVelocity: Unity doesn't move it by one.");
        Watch(Script(Body(Box("Box", V(0, 0), Vector3.one), 1, false, true), "Spinner", "speed", V(2, 0)), "place");
        Scenario("kinematic/force", 1, "A kinematic body is given a force: nothing moves it.");
        Watch(Script(Body(Box("Box", V(0, 0), Vector3.one), 1, false, true), "Pusher", "force", V(200, 0)), "place");
        Scenario("kinematic/dynamic_moved", 1.5f, "A dynamic body is moved by MovePosition each tick through a box in its way.", Place(0.15f, 3), Turn(10, 3));
        Watch(Script(Body(Box("Mover", V(-3, 0), Vector3.one), 1, false), "Carrier", "way", V(4, 0)), "place");
        Watch(Body(Box("Box", V(0, 0), Vector3.one), 1, false), "place");
    }

    void Told()
    {
        for (var how = 0; how < 4; how++)
        {
            Scenario($"told/teleported_{how}", 2, $"A falling ball is put elsewhere, way {how} of Teleporter.", Soft);
            Ground();
            Watch(Script(Body(Ball("Ball", V(0, 5))), "Teleporter", "to", V(3, 4, 1), "turned", V(0, 45, 0), "how", how), "place told bodyAt");
            Scenario($"told/teleported_kinematic_{how}", 1, $"A kinematic box is put elsewhere, way {how} of Teleporter.");
            Watch(Script(Body(Box("Box", V(0, 0), Vector3.one), 1, false, true), "Teleporter", "to", V(3, 4, 1), "turned", V(0, 45, 0), "how", how, "when", 10), "place told bodyAt");
        }
        Scenario("told/moved_by_transform", 2, "A dynamic body on a floor is moved by transform.Translate, as beginners do.", Place(0.1f, 2));
        Ground();
        Watch(Script(Body(Box("Box", V(0, 0.5f), Vector3.one)), "Mover", "move", V(2, 0, 1)), "place");
        Scenario("told/moved_into_a_wall", 2, "A dynamic body is moved by transform.Translate into a wall.", Place(0.15f, 3), Turn(10, 3));
        Ground();
        Wall(2);
        Watch(Script(Body(Box("Box", V(0, 0.5f), Vector3.one)), "Mover", "move", V(3, 0, 0)), "place");
        Scenario("told/turned_by_transform", 2, "A dynamic body in the air is turned by transform.Rotate.");
        Watch(Script(Body(Box("Box", V(0, 0), Vector3.one), 1, false), "Mover", "turn", V(0, 90, 0)), "place turn");
        Scenario("told/becomes_kinematic", 2, "A falling ball becomes kinematic, and later isn't.", Soft);
        Ground();
        Watch(Script(Body(Ball("Ball", V(0, 5))), "Switcher", "kinematic", true, "when", 15, "back", 40), "place");
        Scenario("told/wakes_as_dynamic", 2, "A kinematic ball becomes dynamic and falls.", Soft);
        Ground();
        Watch(Script(Body(Ball("Ball", V(0, 3)), 1, true, true), "Switcher", "kinematic", true, "when", 15), "place");
        Scenario("told/gravity_off_and_on", 2, "A falling ball's useGravity goes off and on.", Soft);
        Watch(Script(Body(Ball("Ball", V(0, 5))), "Switcher", "gravity", true, "when", 15, "back", 40), "place");
        Scenario("told/frozen_and_let_go", 2, "A falling ball is frozen, and let go.", Soft);
        Watch(Script(Body(Ball("Ball", V(0, 5))), "Switcher", "freeze", true, "when", 15, "back", 40), "place");
        Scenario("told/mass_and_drag", 2, "A ball's mass and damping change as it falls.", Place(0.3f));
        Watch(Script(Body(Ball("Ball", V(0, 5))), "Switcher", "mass", 5f, "drag", 3f), "place");
        foreach (var (name, when) in new[] { ("told/values", 10), ("told/values_at_once", 1) })
        {
            Scenario(name, 1, $"What a body of two boxes says of itself, given a speed and a spin in tick {when}.", Number(0.1f, 2));
            var it = Body(Box("Body", V(1, 2), V(1, 1, 1), V(0, 30, 0)), 2.5f, false);
            Box("Part", V(2, 0), V(1, 1, 1), default, it);
            it.GetComponent<Rigidbody>().linearDamping = 0.4f;
            if (when == 1) Watch(Script(it, "Lopsided", "push", V(1, 0, 2), "turn", V(0, 2, 0)), "place speed spin center worldCenter pointSpeed mass");
            else Watch(Script(Script(it, "BodyReader"), "Spinner", "speed", V(1, 0, 2), "spin", V(0, 2, 0), "when", when), "at speed spin center worldCenter pointSpeed mass drag angularDrag kinematic falls");
        }
        string[] lopsided = { "as_made", "collider_off", "child_off", "larger", "woken", "hinged" };
        for (int how = 0; how < lopsided.Length; how++)
        {
            Scenario("lopsided/" + lopsided[how], 1.2f, "A body of two boxes, whose weight isn't about its middle, goes and turns: " + new[] { "nothing else", "one is off for a while", "its child is off for a while",
                "one is larger for a while", "it's off for a while, and goes and turns anew", "it's on a hinge" }[how] + ".", Number(0.1f, 2), Place(0.1f, 2), Turn(4, 2));
            var it = Body(Box("Body", V(0, 2), V(1, 1, 1), V(0, 30, 0)), 2.5f, false);
            var part = Box("Part", V(2, 0), V(1, 1, 1), default, it);
            if (how == 5) it.AddComponent<HingeJoint>().axis = V(0, 1, 0);
            // (An object goes off a tick later in the match: so slowly that a tick of it is little)
            float slowly = how == 2 || how == 4 ? 0.3f : 1;
            Watch(Script(it, "Lopsided", "push", V(1, 0, 2) * slowly, "turn", V(0, 3, 0) * slowly, "part", part, "how", how), "place turn speed spin center");
            if (how == 4) Script(Thing("Waker"), "Waker", "body", it, "push", V(0.6f, 0, 0), "turn", V(0, -1.2f, 0));
        }
        Scenario("told/fastest", 0.5f, "A body's maxLinearVelocity, as Unity has it with nothing set.");
        Watch(Script(Body(Box("Body", V(1, 2), Vector3.one), 1, false), "FastestReader"), "fastest");
        Scenario("told/sleeps", 3, "A box lands and falls asleep, and IsSleeping says so.", Flag(15));
        Ground();
        Watch(Script(Body(Box("Box", V(0, 0.6f), Vector3.one)), "SleepReader"), "asleep");
        Scenario("told/sleeps_in_the_air", 1.6f, "A falling ball is put to sleep with Sleep, and woken.", Place(0.1f), Flag(3));
        Watch(Script(Body(Ball("Ball", V(0, 5))), "SleepReader", "sleepAt", 20, "when", 50), "place asleep");
    }

    /// <summary>A hill 2 m high in the middle of a terrain 20 m square.</summary>
    static void Hill()
    {
        const int across = 33;
        var data = new TerrainData { heightmapResolution = across, size = V(20, 4, 20) };
        var heights = new float[across, across];
        for (var z = 0; z < across; z++)
        {
            for (var x = 0; x < across; x++) heights[z, x] = 0.5f * Mathf.Max(0, 1 - Vector2.Distance(new Vector2(x, z), new Vector2(16, 16)) / 12);
        }
        data.SetHeights(0, 0, heights);
        Saved(data, "Hill");
        Thing("Terrain", V(-10, 0, -10)).AddComponent<TerrainCollider>().terrainData = data;
    }
}
