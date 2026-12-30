// 2D collision and trigger messages: which come, how many and in what order
using EngineAgainstMatch;
using UnityEngine;

public class Messages2D : Cases2D
{
    const string Hits = "enters exits said", Ins = "cameIn wentOut said";

    // Rest and sleep come a few ticks apart in the two, so a Stay's count is a number that may be off
    static readonly Allowed Loose = Number(15);

    static GameObject Heard(GameObject on, string what)
    {
        Watch(on, what == Hits ? "stays" : "stayedIn", "number");
        return Watch(on, what);
    }

    protected override void Make()
    {
        Scenario("messages/lands", 2, "A box lands on a floor and hears it.", Loose);
        Ground();
        Heard(Script(Body(Box("Box", V(0, 2), Vector2.one)), "Listener2D"), Hits);
        Scenario("messages/both_hear", 2, "Two balls in the air meet, and each hears it.", Loose);
        Heard(Script(Script(Body(Ball("First", V(-2, 0)), 1, 0), "Listener2D"), "Spinner2D", "speed", P(3, 0)), Hits);
        Heard(Script(Body(Ball("Second", V(0, 0)), 1, 0), "Listener2D"), Hits);
        Scenario("messages/scenery_hears", 2, "A floor with a script hears the ball that lands on it.", Loose);
        Heard(Script(Ground(), "Listener2D"), Hits);
        Body(Ball("Ball", V(0, 2)));
        Scenario("messages/two_colliders", 2, "A body of two colliders lands: a message for each.", Loose);
        Ground();
        var two = Box("Body", V(0, 2), Vector2.one);
        two.AddComponent<BoxCollider2D>().offset = P(2, 0);
        Heard(Script(Body(two), "Listener2D"), Hits);
        Scenario("messages/child_collider", 2, "A body whose collider is a child's lands: who hears it.", Loose);
        Ground();
        var parent = Heard(Script(Body(Thing("Body", V(0, 2))), "Listener2D"), Hits);
        Heard(Script(Box("Part", V(0, 0), Vector2.one, 0, parent), "Listener2D"), Hits);
        Scenario("messages/star", 2, "A star, a polygon that isn't convex, lands on a floor: one message, though it is cut into pieces.", Loose);
        Ground();
        var star = Body(Polygon("Star", V(0, 2), Star));
        star.GetComponent<Rigidbody2D>().constraints = RigidbodyConstraints2D.FreezeRotation;
        Heard(Script(star, "Listener2D"), Hits);
        Scenario("messages/star_floor", 2, "A ball falls between two points of a star that lies there, and touches both.", Loose);
        Polygon("Star", V(0, 0), Star);
        Heard(Script(Body(Ball("Ball", V(0.36f, 2), 0.25f)), "Listener2D"), Hits);
        Scenario("messages/kinematic_into_wall", 2, "A kinematic box is moved into a wall: Unity sends nothing.", Loose);
        Heard(Script(Script(Kinematic(Box("Box", V(-2, 0), Vector2.one)), "Listener2D"), "Carrier2D", "way", P(4, 0)), Hits);
        Wall(0);
        Scenario("messages/full_kinematic", 2, "The same with Use Full Kinematic Contacts: Unity sends it.", Loose);
        var full = Kinematic(Box("Box", V(-2, 0), Vector2.one));
        full.GetComponent<Rigidbody2D>().useFullKinematicContacts = true;
        Heard(Script(Script(full, "Listener2D"), "Carrier2D", "way", P(4, 0)), Hits);
        Wall(0);
        Scenario("messages/collision_read", 1.5f, "A ball lands and reads its Collision2D.", Number(0.3f, 2));
        Ground();
        Watch(Script(Body(Ball("Ball", V(1, 2))), "Knocker2D"), "hits points normal point relative");
        Scenario("messages/collision_read_box", 1.5f, "A box lands flat and reads its Collision2D.", Number(0.3f, 2));
        Ground();
        Watch(Script(Body(Box("Box", V(1, 2), Vector2.one)), "Knocker2D"), "hits points normal relative");
        Scenario("messages/collision_read_floor", 1.5f, "A floor reads the Collision2D of the ball that lands on it.", Number(0.3f, 2));
        Watch(Script(Ground(), "Knocker2D"), "hits points normal point relative");
        Body(Ball("Ball", V(1, 2)));
        Scenario("messages/one_way", 2, "A ball goes up through a one-way platform and lands on it.", Loose, Count(3), Word(3));
        var platform = Box("Platform", V(0, 1), P(4, 0.4f));
        platform.GetComponent<BoxCollider2D>().usedByEffector = true;
        platform.AddComponent<PlatformEffector2D>().surfaceArc = 170;
        Heard(Script(Script(Body(Ball("Ball", V(0, -0.5f), 0.3f)), "Spinner2D", "speed", P(0, 8)), "Listener2D"), Hits);

        Scenario("triggers/passes", 2, "A box falls through a trigger.", Loose);
        Heard(Script(Trigger(Box("Zone", V(0, 0), P(3, 2))), "Listener2D"), Ins);
        Heard(Script(Body(Box("Box", V(0, 4), Vector2.one)), "Listener2D"), Ins);
        Scenario("triggers/stands_in", 1, "A box with no gravity is in a trigger from the start.", Loose);
        Heard(Script(Trigger(Box("Zone", V(0, 0), P(3, 2))), "Listener2D"), Ins);
        Heard(Script(Body(Box("Box", V(0, 0), Vector2.one), 1, 0), "Listener2D"), Ins);
        Scenario("triggers/kinematic", 2, "A kinematic box is moved through a trigger with no body.", Loose);
        Heard(Script(Trigger(Box("Zone", V(0, 0), P(2, 2))), "Listener2D"), Ins);
        Heard(Script(Script(Kinematic(Box("Box", V(-3, 0), Vector2.one)), "Listener2D"), "Carrier2D", "way", P(6, 0)), Ins);
        Scenario("triggers/kinematic_zone", 2, "A kinematic trigger is moved over a wall, a kinematic body and a dynamic one.", Loose);
        Heard(Script(Script(Kinematic(Trigger(Box("Zone", V(-3, 0), Vector2.one))), "Listener2D"), "Carrier2D", "way", P(7, 0)), Ins);
        Box("Wall", V(-1.5f, 0), P(0.5f, 3));
        Kinematic(Ball("Still", V(0.5f, 0), 0.3f));
        Body(Ball("Ball", V(2.5f, 0), 0.3f), 1, 0);
        Scenario("triggers/no_body", 3, "A collider with no body is moved by its transform through a trigger with none: Unity sends nothing.", Loose);
        Heard(Script(Trigger(Box("Zone", V(0, 0), P(2, 2))), "Listener2D"), Ins);
        Script(Box("Box", V(-3, 0), Vector2.one), "Mover", "move", V(2, 0));
        Scenario("triggers/scenery", 1, "A trigger with no body overlaps a wall: Unity sends nothing.", Loose);
        Heard(Script(Trigger(Box("Zone", V(0, 0), P(3, 2))), "Listener2D"), Ins);
        Box("Wall", V(1, 0), Vector2.one);
        Scenario("triggers/two", 2, "Two bodies that are triggers pass each other: Unity sends both a message.", Loose);
        Heard(Script(Script(Body(Trigger(Box("First", V(-2, 0), Vector2.one)), 1, 0), "Listener2D"), "Spinner2D", "speed", P(3, 0)), Ins);
        Heard(Script(Body(Trigger(Box("Second", V(0, 0), Vector2.one)), 1, 0), "Listener2D"), Ins);
        Scenario("triggers/star", 2, "A ball falls through a trigger that is a star: one Enter and one Exit.", Loose);
        Heard(Script(Trigger(Polygon("Star", V(0, 0), Star)), "Listener2D"), Ins);
        Body(Ball("Ball", V(0.1f, 3), 0.2f));
        Scenario("triggers/hollow", 2, "A ball falls through a trigger with a gap in it, in at its top, out in the gap, and in again.", Loose);
        Heard(Script(Trigger(Polygon("Zone", V(0, 0), Hollow)), "Listener2D"), Ins);
        Body(Ball("Ball", V(-0.5f, 2.5f), 0.1f));
        Scenario("triggers/hitbox", 1.4f, "A child's trigger of a body meets a box: the child's script and the body's both hear it.", Loose);
        var body = Heard(Script(Script(Body(Box("Body", V(-3, 0), Vector2.one), 1, 0), "Listener2D"), "Spinner2D", "speed", P(3, 0)), Ins);
        Heard(Script(Trigger(Box("Sword", V(1, 0), P(1, 0.2f), 0, body)), "Listener2D"), Ins);
        Box("Dummy", V(1, 0), Vector2.one);
        Scenario("triggers/compound", 2, "A body of three colliders falls through a trigger.", Loose);
        Watch(Script(Trigger(Box("Zone", V(0, 0), P(6, 2))), "Listener2D"), "cameIn wentOut");
        body = Script(Body(Thing("Body", V(0, 4))), "Listener2D");
        for (var i = 0; i < 3; i++) Ball("Part" + i, V(i - 1, 0), 0.4f, body);
        Watch(body, "cameIn wentOut");

        Scenario("layers/matrix", 2, "A ball of layer Ghost falls through a floor of Default, which the matrix keeps apart.", Place(0.1f, 2));
        Ground();
        Watch(Script(Layer(Body(Ball("Ghost", V(0, 2))), Ghost), "Listener2D"), "place enters");
        Watch(Script(Body(Ball("Other", V(3, 2))), "Listener2D"), "place enters");
        Scenario("layers/exclude", 2, "A ball whose Exclude Layers has Default falls through the floor.", Place(0.1f, 2));
        Ground();
        var ball = Body(Ball("Ball", V(0, 2)));
        ball.GetComponent<Collider2D>().excludeLayers = 1;
        Watch(ball, "place");
        Scenario("layers/body_excludes", 2, "A ball whose Rigidbody2D's Exclude Layers has Default falls through the floor.", Place(0.1f, 2));
        Ground();
        ball = Body(Ball("Ball", V(0, 2)));
        ball.GetComponent<Rigidbody2D>().excludeLayers = 1;
        Watch(ball, "place");
        Scenario("layers/changed", 2, "A script gives a ball on a floor another layer: it falls through.", Place(0.1f, 3));
        Ground();
        Watch(Script(Body(Ball("Ball", V(0, 0.52f))), "Relayer"), "place");
        Scenario("layers/ignore_collision", 2, "A script has a ball's collider ignore the floor's.", Place(0.1f, 3));
        var floor = Ground();
        Watch(Script(Body(Ball("Ball", V(0, 0.52f))), "Ignorer2D", "floor", floor), "place");

        var names = new[] { "destroyed", "turned_off", "collider_off", "off_and_on" };
        for (var how = 0; how < 4; how++)
        {
            Scenario($"endings/floor_{names[how]}", 2, $"The floor under a box is {names[how].Replace('_', ' ')}: whether OnCollisionExit2D comes.", Place(0.1f, 3));
            floor = Box("Floor", V(0, -0.5f), P(4, 1));
            Watch(Script(Body(Box("Box", V(0, 0.52f), Vector2.one)), "Listener2D"), "place enters exits said");
            Script(Thing("Ender"), "Ender2D", "target", floor, "how", how);
            Scenario($"endings/zone_{names[how]}", 2, $"A trigger with a box in it is {names[how].Replace('_', ' ')}: whether OnTriggerExit2D comes.");
            var zone = Trigger(Box("Zone", V(0, 0), P(3, 2)));
            Watch(Script(Body(Box("Box", V(0, 0), Vector2.one), 1, 0), "Listener2D"), "cameIn wentOut said");
            Script(Thing("Ender"), "Ender2D", "target", zone, "how", how);
            Scenario($"endings/in_zone_{names[how]}", 2, $"A box in a trigger is {names[how].Replace('_', ' ')}: whether the trigger hears OnTriggerExit2D.");
            Watch(Script(Trigger(Box("Zone", V(0, 0), P(3, 2))), "Listener2D"), "cameIn wentOut said");
            Script(Thing("Ender"), "Ender2D", "target", Body(Box("Box", V(0, 0), Vector2.one), 1, 0), "how", how);
        }
    }
}
