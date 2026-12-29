// Collision and trigger messages: which come, how many, in what order, and what they say
using EngineAgainstMatch;
using UnityEngine;

public class Messages3D : Cases3D
{
    const string Hits = "enters exits said", Ins = "cameIn wentOut said";

    protected override void Make()
    {
        Collisions();
        Triggers();
        Layers();
        Endings();
    }

    // How long two touch differs by a tick or two with the solver, and a body falls asleep 10 ticks later in the match, so a Stay's count is a
    // number that may be off
    static GameObject Heard(GameObject on, string what)
    {
        Watch(on, what == Hits ? "stays" : "stayedIn", "number");
        return Watch(on, what);
    }

    static readonly Allowed Loose = Number(25);

    void Collisions()
    {
        Scenario("messages/lands", 2, "A box lands on a floor and hears it.", Soft[0], Soft[1], Loose);
        Ground();
        Heard(Script(Body(Box("Box", V(0, 2), Vector3.one)), "Listener"), Hits);
        Scenario("messages/lifted_off", 2, "A box on a floor is put in the air by a script, falls and lands again.", Loose);
        Ground();
        Heard(Script(Script(Body(Box("Box", V(0, 0.5f), Vector3.one)), "Listener"), "Teleporter", "to", V(0, 2), "how", 1), Hits);
        Scenario("messages/both_hear", 2, "Two boxes in the air meet, and each hears it.", Loose);
        Heard(Script(Script(Body(Box("First", V(-2, 0), Vector3.one), 1, false), "Listener"), "Spinner", "speed", V(3, 0)), Hits);
        Heard(Script(Body(Box("Second", V(0, 0), Vector3.one), 1, false), "Listener"), Hits);
        Scenario("messages/scenery_hears", 2, "A floor with a script hears the ball that lands on it.", Loose);
        Heard(Script(Ground(), "Listener"), Hits);
        Body(Ball("Ball", V(0, 2)));
        Scenario("messages/two_colliders", 2, "A body of two colliders lands: a message for each.", Loose);
        Ground();
        var two = Box("Body", V(0, 2), Vector3.one);
        two.AddComponent<BoxCollider>().center = V(2, 0);
        two.GetComponents<BoxCollider>()[1].size = Vector3.one;
        Heard(Script(Body(two), "Listener"), Hits);
        Scenario("messages/child_collider", 2, "A body whose collider is a child's lands: the body's object hears it, and the child's doesn't.", Loose);
        Ground();
        var parent = Script(Body(Thing("Body", V(0, 2))), "Listener");
        Heard(parent, Hits);
        Heard(Script(Box("Part", V(0, 0), Vector3.one, default, parent), "Listener"), Hits);
        Scenario("messages/two_floors", 3, "A box slides from one floor's box to the next's, icy both.", Loose);
        Of(Box("First", V(-5, -0.5f), V(10, 1, 4)), Made("Ice", 0));
        Of(Box("Second", V(5, -0.5f), V(10, 1, 4)), Made("Ice2", 0));
        Heard(Script(Script(Of(Body(Box("Box", V(-2, 0.5f), Vector3.one)), Made("Ice3", 0)), "Listener"), "Spinner", "speed", V(2, 0)), Hits);
        Scenario("messages/kinematic_hears", 2, "A ball lands on a kinematic body, which hears it.", Loose);
        Heard(Script(Body(Box("Floor", V(0, -0.5f), V(4, 1, 4)), 1, false, true), "Listener"), Hits);
        Heard(Script(Body(Ball("Ball", V(0, 2))), "Listener"), Hits);
        Scenario("messages/two_kinematic", 2, "A kinematic box is moved into another: Unity sends no collision.", Loose);
        Heard(Script(Script(Body(Box("First", V(-2, 0), Vector3.one), 1, false, true), "Listener"), "Carrier", "way", V(4, 0)), Hits);
        Heard(Script(Body(Box("Second", V(0, 0), Vector3.one), 1, false, true), "Listener"), Hits);
        Scenario("messages/kinematic_into_wall", 2, "A kinematic box is moved into a wall: Unity sends no collision.", Loose);
        Heard(Script(Script(Body(Box("Box", V(-2, 0), Vector3.one), 1, false, true), "Listener"), "Carrier", "way", V(4, 0)), Hits);
        Wall(0);
        Scenario("messages/sleeper", 4, "A box lies on a floor and falls asleep: Unity sends no Stay then.", Number(25));
        Ground();
        Heard(Script(Body(Box("Box", V(0, 0.5f), Vector3.one)), "Listener"), Hits);
        Scenario("messages/collision_read", 1.5f, "A ball lands and reads its Collision: contactCount, normal, point, relativeVelocity, impulse.", Number(0.3f, 2));
        Ground();
        Watch(Script(Body(Ball("Ball", V(1, 2)), 2), "Knocker"), "hits points normal point relative hardest impulse");
        Scenario("messages/collision_read_box", 1.5f, "A box lands flat and reads its Collision.", Number(0.3f, 2));
        Ground();
        Watch(Script(Body(Box("Box", V(1, 2), Vector3.one), 2), "Knocker"), "hits points normal relative hardest impulse");
        Scenario("messages/collision_read_floor", 1.5f, "A floor reads the Collision of the ball that lands on it: the other way round.", Number(0.3f, 2));
        Watch(Script(Ground(), "Knocker"), "hits points normal point relative hardest impulse");
        Body(Ball("Ball", V(1, 2)), 2);
        Scenario("messages/collision_read_moving", 1.5f, "Two balls in the air meet, and each reads its Collision.", Number(0.3f, 2));
        Watch(Script(Script(Body(Ball("First", V(-2, 0)), 1, false), "Knocker"), "Spinner", "speed", V(4, 0)), "hits points normal point relative hardest impulse");
        Watch(Script(Body(Ball("Second", V(0, 0.3f)), 1, false), "Knocker"), "hits points normal point relative hardest impulse");
        Scenario("messages/bounces_counted", 3, "A ball that bounces hears each touch and each parting.", Count(12), Word(12));
        var bouncy = Made("Bouncy", 0, 0.7f);
        Of(Ground(), bouncy);
        Watch(Script(Of(Body(Ball("Ball", V(0, 1.5f))), bouncy), "Listener"), "enters exits said");
        Scenario("messages/asks_who", 2, "A box lands on a floor of layer Enemy, and asks its tag, layer and scripts.");
        Script(Layer(Ground(), Enemy), "Listener");
        Watch(Script(Body(Box("Box", V(0, 2), Vector3.one)), "TagListener"), "coins enemies scripts others");
    }

    void Triggers()
    {
        Scenario("triggers/passes", 2, "A box falls through a trigger.", Loose);
        Heard(Script(Trigger(Box("Zone", V(0, 0), V(3, 2, 3))), "Listener"), Ins);
        Heard(Script(Body(Box("Box", V(0, 4), Vector3.one)), "Listener"), Ins);
        Scenario("triggers/stands_in", 1, "A box with no gravity is in a trigger from the start.", Loose);
        Heard(Script(Trigger(Box("Zone", V(0, 0), V(3, 2, 3))), "Listener"), Ins);
        Heard(Script(Body(Box("Box", V(0, 0), Vector3.one), 1, false), "Listener"), Ins);
        Scenario("triggers/kinematic", 2, "A kinematic box is moved through a trigger.", Loose);
        Heard(Script(Trigger(Box("Zone", V(0, 0), V(2, 2, 2))), "Listener"), Ins);
        Heard(Script(Script(Body(Box("Box", V(-3, 0), Vector3.one), 1, false, true), "Listener"), "Carrier", "way", V(6, 0)), Ins);
        Scenario("triggers/kinematic_zone", 3, "A kinematic body that is a trigger is moved over a wall and over a body.", Loose);
        Heard(Script(Script(Body(Trigger(Box("Zone", V(-3, 0), Vector3.one)), 1, false, true), "Listener"), "Carrier", "way", V(6, 0)), Ins);
        Box("Wall", V(-1, 0), V(0.5f, 3, 3));
        Body(Ball("Ball", V(1.5f, 0)), 1, false);
        Scenario("triggers/no_body", 3, "A collider with no body is moved by its transform through a trigger with none: Unity sends nothing.", Loose);
        Heard(Script(Trigger(Box("Zone", V(0, 0), V(2, 2, 2))), "Listener"), Ins);
        Script(Box("Box", V(-3, 0), Vector3.one), "Mover", "move", V(2, 0));
        Scenario("triggers/two", 2, "Two bodies that are triggers pass each other: Unity sends both a message.", Loose);
        Heard(Script(Script(Body(Trigger(Box("First", V(-2, 0), Vector3.one)), 1, false), "Listener"), "Spinner", "speed", V(3, 0)), Ins);
        Heard(Script(Body(Trigger(Box("Second", V(0, 0), Vector3.one)), 1, false), "Listener"), Ins);
        Scenario("triggers/scenery", 1, "A trigger with no body overlaps a wall: Unity sends nothing.", Loose);
        Heard(Script(Trigger(Box("Zone", V(0, 0), V(3, 2, 3))), "Listener"), Ins);
        Box("Wall", V(1, 0), Vector3.one);
        Scenario("triggers/hitbox", 2, "A child's trigger of a body meets a box: the child's script and the body's both hear it.", Loose);
        var body = Script(Script(Body(Box("Body", V(-3, 0), Vector3.one), 1, false), "Listener"), "Spinner", "speed", V(3, 0));
        Heard(body, Ins);
        Heard(Script(Trigger(Box("Sword", V(1, 0), V(1, 0.2f, 0.2f), default, body)), "Listener"), Ins);
        Box("Dummy", V(1, 0), Vector3.one);
        Scenario("triggers/compound", 2, "A body of three colliders falls through a trigger: a message for each.", Loose);
        Watch(Script(Trigger(Box("Zone", V(0, 0), V(6, 2, 3))), "Listener"), "cameIn wentOut");
        body = Script(Body(Thing("Body", V(0, 4))), "Listener");
        for (var i = 0; i < 3; i++) Ball("Part" + i, V(i - 1, 0), 0.4f, body);
        Watch(body, "cameIn wentOut");
        Scenario("triggers/sphere_and_capsule", 2, "Balls fall through a sphere's and a capsule's trigger.", Loose);
        Heard(Script(Trigger(Ball("Sphere", V(0, 0), 1)), "Listener"), Ins);
        Heard(Script(Trigger(Capsule("Capsule", V(5, 0), 0.8f, 3)), "Listener"), Ins);
        Body(Ball("First", V(0.5f, 4), 0.3f));
        Body(Ball("Second", V(5.5f, 4), 0.3f));
        Scenario("triggers/convex_mesh", 2, "A ball falls through a trigger that is a convex mesh.", Loose);
        Heard(Script(Trigger(Wedge("Zone", V(0, 0), true)), "Listener"), Ins);
        Body(Ball("Ball", V(-0.5f, 4), 0.3f));
        Scenario("triggers/coin", 2, "A ball rolls through a coin, a trigger with a tag, and asks its tag.");
        Ground();
        var coin = Trigger(Ball("Coin", V(0, 0.5f), 0.3f));
        coin.tag = "Coin";
        Layer(Trigger(Box("Enemy", V(2, 0.5f), Vector3.one)), Enemy);
        Script(Trigger(Box("Third", V(4, 0.5f), Vector3.one)), "Listener");
        Watch(Script(Script(Body(Ball("Ball", V(-2, 0.5f))), "Spinner", "speed", V(5, 0)), "TagListener"), "coins enemies scripts");
    }

    void Layers()
    {
        Scenario("layers/matrix", 2, "A ball of layer Ghost falls through a floor of Default, which the matrix keeps apart.");
        Ground();
        Watch(Script(Layer(Body(Ball("Ghost", V(0, 2))), Ghost), "Listener"), "place enters");
        Watch(Script(Body(Ball("Other", V(3, 2))), "Listener"), "enters");
        Scenario("layers/itself", 2, "Boxes of layer Solo, which doesn't meet itself, fall on one another on a floor.", Place(0.1f, 2));
        Ground();
        Watch(Layer(Body(Box("Low", V(0, 0.5f), Vector3.one)), Solo), "place");
        Watch(Layer(Body(Box("High", V(0, 3), Vector3.one)), Solo), "place");
        Scenario("layers/triggers", 2, "A ball of layer Ghost falls through a trigger of Default: no message.");
        Watch(Script(Trigger(Box("Zone", V(0, 0), V(3, 2, 3))), "Listener"), "cameIn wentOut");
        Layer(Body(Ball("Ghost", V(0, 3))), Ghost);
        Scenario("layers/child", 2, "A body of Default whose collider is a child of layer Ghost falls through the floor.");
        Ground();
        var body = Body(Thing("Body", V(0, 2)));
        Layer(Ball("Part", V(0, 0), 0.5f, body), Ghost);
        Watch(body, "place");
        Scenario("layers/exclude", 2, "A ball whose Exclude Layers has Default falls through the floor.");
        Ground();
        var ball = Body(Ball("Ball", V(0, 2)));
        ball.GetComponent<Collider>().excludeLayers = 1;
        Watch(ball, "place");
        Scenario("layers/include", 2, "A ball of layer Ghost whose Include Layers has Default lands on the floor.", Soft);
        Ground();
        ball = Layer(Body(Ball("Ball", V(0, 2))), Ghost);
        ball.GetComponent<Collider>().includeLayers = 1;
        ball.GetComponent<Collider>().layerOverridePriority = 1;
        Watch(ball, "place");
        Scenario("layers/body_excludes", 2, "A ball whose Rigidbody's Exclude Layers has Default falls through the floor.");
        Ground();
        ball = Body(Ball("Ball", V(0, 2)));
        ball.GetComponent<Rigidbody>().excludeLayers = 1;
        Watch(ball, "place");
        Scenario("layers/changed", 2, "A script gives a ball on a floor another layer: it falls through.", Place(0.05f, 3));
        Ground();
        Watch(Script(Body(Ball("Ball", V(0, 0.5f))), "Relayer"), "place");
        Scenario("layers/ignore_collision", 2, "A script has a ball's collider ignore the floor's: Physics.IgnoreCollision.", Place(0.05f, 3));
        var floor = Ground();
        Watch(Script(Body(Ball("Ball", V(0, 0.5f))), "Ignorer", "floor", floor), "place");
        Scenario("layers/detect_collisions", 2, "A script turns a body's detectCollisions off: it falls through the floor.", Place(0.05f, 3));
        Ground();
        Watch(Script(Body(Ball("Ball", V(0, 0.5f))), "Undetected"), "place");
    }

    void Endings()
    {
        var names = new[] { "destroyed", "turned_off", "collider_off", "off_and_on" };
        for (var how = 0; how < 4; how++)
        {
            Scenario($"endings/floor_{names[how]}", 2, $"The floor under a box is {names[how].Replace('_', ' ')}: whether OnCollisionExit comes.", Loose, Place(0.05f, 3));
            var floor = Box("Floor", V(0, -0.5f), V(4, 1, 4));
            Watch(Script(Body(Box("Box", V(0, 0.5f), Vector3.one)), "Listener"), "place enters exits said");
            Script(Thing("Ender"), "Ender", "target", floor, "how", how);
            Scenario($"endings/zone_{names[how]}", 2, $"A trigger with a box in it is {names[how].Replace('_', ' ')}: whether OnTriggerExit comes.", Loose);
            var zone = Trigger(Box("Zone", V(0, 0), V(3, 2, 3)));
            Watch(Script(Body(Box("Box", V(0, 0), Vector3.one), 1, false), "Listener"), "cameIn wentOut said");
            Script(Thing("Ender"), "Ender", "target", zone, "how", how);
            Scenario($"endings/in_zone_{names[how]}", 2, $"A box in a trigger is {names[how].Replace('_', ' ')}: whether the trigger hears OnTriggerExit.", Loose);
            Watch(Script(Trigger(Box("Zone", V(0, 0), V(3, 2, 3))), "Listener"), "cameIn wentOut said");
            var box = Body(Box("Box", V(0, 0), Vector3.one), 1, false);
            Script(Thing("Ender"), "Ender", "target", box, "how", how);
        }
    }

    /// <summary>A wedge 3 m long, 2 m high and 2 m deep, high at -x: a mesh of 8 triangles.</summary>
    static GameObject Wedge(string name, Vector3 at, bool convex) => Shape(name, at, new[] {
        V(-1.5f, -1, -1), V(-1.5f, 1, -1), V(1.5f, -1, -1), V(-1.5f, -1, 1), V(-1.5f, 1, 1), V(1.5f, -1, 1) },
        new[] { 0, 1, 2, 3, 5, 4, 0, 2, 5, 0, 5, 3, 0, 3, 4, 0, 4, 1, 1, 4, 5, 1, 5, 2 }, convex);
}
