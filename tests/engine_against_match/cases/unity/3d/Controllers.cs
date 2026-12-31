// CharacterController: slopes, steps, walls, ledges, jumps, and what it does to others
using EngineAgainstMatch;
using UnityEngine;

public class Controllers3D : Cases3D
{
    const string Told = "place grounded sides above";

    // The match's first tick finds nothing to stand on, as the page says: `walks/first_tick` shows that, and the rest begin after
    void Walking(string name, float seconds, string says, params Allowed[] allow)
    {
        Scenario("walks/" + name, seconds, says, allow);
        After(0.2f);
    }

    static GameObject Hero(Vector3 at, params object[] values)
    {
        var hero = Thing("Hero", at);
        var its = hero.AddComponent<CharacterController>();
        its.height = 2;
        its.radius = 0.5f;
        return Watch(Script(hero, "Walker", values), Told);
    }

    protected override void Make()
    {
        Scenario("walks/first_tick", 0.5f, "A character stands on a floor from the start.");
        Ground();
        Hero(V(0, 1.08f));
        Walking("flat", 2, "A character walks on a flat floor, and stops after a second.");
        Ground();
        Hero(V(0, 1.08f), "run", V(3, 0, 1), "until", 50);
        Walking("jumps", 2, "A character jumps as it runs.", Place(0.05f, 2));
        Ground();
        Hero(V(0, 1.08f), "run", V(4, 0), "jump", 30);
        Walking("falls", 2, "A character starts 3 m above a floor.", Place(0.05f, 2));
        Ground();
        Hero(V(0, 4));
        foreach (var degrees in new[] { 20, 40, 44, 46, 60, 80 })
        {
            Walking($"slope_{degrees}", 2, $"A character with a Slope Limit of 45 walks at a slope of {degrees} degrees.", Place(0.1f, 2), Flag(2));
            Ground();
            Ramp(degrees, V(2, 0));
            Hero(V(0, 1.08f), "run", V(3, 0));
            Walking($"down_{degrees}", 2, $"A character walks down a slope of {degrees} degrees.", Place(0.1f, 2), Flag(4));
            Ground();
            Ramp(degrees, V(0, 0));
            var up = Quaternion.Euler(0, 0, degrees);
            Hero(up * V(5, 0.5f) + V(0, 0.65f), "run", V(-3, 0));
        }
        Walking("stands_on_steep", 2, "A character is let go on a slope of 60 degrees and isn't moved but by its fall.", Place(0.12f, 2));
        Ramp(60);
        Hero(Quaternion.Euler(0, 0, 60) * V(12, 0.5f) + V(0, 0.7f));
        Walking("slope_limit_30", 2, "A character with a Slope Limit of 30 walks at a slope of 35 degrees.", Place(0.1f, 2));
        Ground();
        Ramp(35, V(2, 0));
        Hero(V(0, 1.08f), "run", V(3, 0)).GetComponent<CharacterController>().slopeLimit = 30;
        foreach (var height in new[] { 10, 25, 29, 32, 40, 60 })
        {
            Walking($"step_{height}", 2, $"A character with a Step Offset of 0.3 walks at a step of {height} cm.", Place(0.1f, 2), Flag(2));
            Ground();
            Box("Step", V(4.5f, height / 200f), V(5, height / 100f, 6));
            Hero(V(0, 1.08f), "run", V(3, 0));
        }
        Walking("stairs", 3, "A character walks up ten steps of 20 cm.", Place(0.1f, 3));
        Ground();
        for (var i = 0; i < 10; i++) Box("Step" + i, V(2.2f + i * 0.4f, 0.1f + i * 0.1f), V(0.4f, 0.2f + i * 0.2f, 4));
        Hero(V(0, 1.08f), "run", V(2.5f, 0));
        Walking("stairs_down", 3, "A character walks down ten steps of 20 cm.", Place(0.1f, 3), Flag(3));
        Ground();
        Box("Top", V(-3, 1), V(4, 2, 4));
        for (var i = 0; i < 10; i++) Box("Step" + i, V(-0.8f + i * 0.4f, 1 - i * 0.1f), V(0.4f, 2 - i * 0.2f, 4));
        Hero(V(-3, 3.08f), "run", V(2.5f, 0));
        Walking("step_offset_0", 2, "A character with a Step Offset of 0 walks at a step of 10 cm.", Place(0.06f, 2));
        Ground();
        Box("Step", V(4.5f, 0.05f), V(5, 0.1f, 6));
        Hero(V(0, 1.08f), "run", V(3, 0)).GetComponent<CharacterController>().stepOffset = 0;
        Walking("jumps_at_step", 2, "A character jumps at a ledge 60 cm high and lands on it.", Place(0.08f, 3), Flag(2));
        Ground();
        Box("Step", V(4.5f, 0.3f), V(5, 0.6f, 6));
        Hero(V(0, 1.08f), "run", V(3, 0), "jump", 20);
        foreach (var turned in new[] { 0, 30, 60 })
        {
            Walking($"wall_{turned}", 2, $"A character walks at a wall that stands {turned} degrees to its way.", Place(0.05f, 2));
            Ground();
            Wall(3, turned);
            Hero(V(0, 1.08f), "run", V(4, 0));
        }
        Walking("corner", 2, "A character walks into a corner of two walls.", Place(0.05f, 2));
        Ground();
        Wall(3, 30);
        Wall(3, -30, "Other");
        Hero(V(0, 1.08f, 0.5f), "run", V(4, 0, 0.5f));
        Walking("leaning_wall", 2, "A character walks at a wall that leans over it.", Place(0.15f, 2), Flag(5));
        Ground();
        Box("Wall", V(3.2f, 2), V(1, 9, 8), V(0, 0, 35));
        Hero(V(-1, 1.08f), "run", V(3, 0));
        Walking("sloping_ceiling", 2, "A character walks under a ceiling that comes down to the floor.", Place(0.1f, 2), Flag(8));
        Ground();
        Box("Ceiling", V(3, 1.7f), V(6, 1, 8), V(0, 0, -20));
        Hero(V(-3, 1.08f), "run", V(3, 0));
        Walking("ramp_under_a_beam", 2, "A character walks up a ramp of 25 degrees until its head is at a beam.", Place(0.1f, 2), Flag(2));
        Ground();
        Ramp(25, V(0, 0));
        Box("Beam", V(5, 3.1f), V(12, 1, 8));
        Hero(V(-2, 1.08f), "run", V(3, 0));
        Walking("gap_too_narrow", 2, "A character 1 m wide walks at a gap of 95 cm.", Place(0.1f, 2), Flag(2));
        Ground();
        Box("Left", V(3, 2, 1.975f), V(1, 4, 3));
        Box("Right", V(3, 2, -1.975f), V(1, 4, 3));
        Hero(V(0, 1.08f), "run", V(3, 0));
        Walking("pillar", 2, "A character walks past a pillar it just grazes.", Place(0.12f, 2), Flag(6));
        Ground();
        Capsule("Pillar", V(3, 1, 0.5f), 0.5f, 4);
        Hero(V(0, 1.08f), "run", V(4, 0));
        Walking("fast", 1, "A character moves half its width in a tick at a wall 20 cm thick.", Place(0.05f, 2));
        Ground();
        Box("Wall", V(8, 2), V(0.2f, 4, 6));
        Hero(V(0, 1.08f), "run", V(25, 0));
        Walking("ceiling", 2, "A character jumps under a low ceiling: it hits it and falls.", Place(0.05f, 2));
        Ground();
        Box("Ceiling", V(0, 3), V(6, 1, 6));
        Hero(V(0, 1.08f), "jump", 20, "jumpSpeed", 6f);
        Walking("ledge", 2, "A character walks off a ledge 2 m high.", Place(0.2f, 3), Flag(3));
        Ground();
        Box("Ledge", V(-2, 1), V(6, 2, 4));
        Hero(V(-1, 3.08f), "run", V(4, 0));
        Walking("edge", 2, "A character stands with its middle past a ledge's edge.", Place(0.06f, 3), Flag(3));
        Ground();
        Box("Ledge", V(-2, 1), V(4, 2, 4));
        Hero(V(0.3f, 3.08f));
        Walking("gap", 1.5f, "A character runs over a gap 50 cm wide.", Place(0.08f, 3), Flag(3));
        Box("First", V(-3, -0.5f), V(8, 1, 4));
        Box("Second", V(5.5f, -0.5f), V(8, 1, 4));
        Hero(V(-2, 1.08f), "run", V(5, 0));
        Walking("mesh_floor", 2, "A character walks on a floor of a mesh, over the edge between its triangles.");
        Quad("Ground", 10);
        Hero(V(-2, 1.08f, 0.4f), "run", V(3, 0, 0.5f));
        Walking("terrain", 2, "A character walks up a terrain's hill.", Place(0.06f, 2));
        const int across = 33;
        var data = new TerrainData { heightmapResolution = across, size = V(20, 4, 20) };
        var heights = new float[across, across];
        for (var z = 0; z < across; z++) for (var x = 0; x < across; x++) heights[z, x] = 0.5f * Mathf.Max(0, 1 - Vector2.Distance(new Vector2(x, z), new Vector2(16, 16)) / 12);
        data.SetHeights(0, 0, heights);
        Thing("Terrain", V(-10, 0, -10)).AddComponent<TerrainCollider>().terrainData = Saved(data, "Hill");
        Hero(V(-9, 1.08f), "run", V(4, 0));
        Walking("small", 2, "A small character with a Center off its object, and a thin skin.");
        Ground();
        var small = Hero(V(0, 0.02f), "run", V(2, 0)).GetComponent<CharacterController>();
        small.height = 1;
        small.radius = 0.25f;
        small.center = V(0, 0.52f);
        small.skinWidth = 0.02f;
        Walking("scaled", 2, "A character whose object is scaled 2 walks at a step of 40 cm.", Place(0.06f, 2));
        Ground();
        Box("Step", V(4.5f, 0.2f), V(5, 0.4f, 6));
        Hero(V(0, 2.2f), "run", V(3, 0)).transform.localScale = V(2, 2, 2);
        Walking("scaled_uneven", 2, "A character whose object is scaled (1, 0.5, 1) walks at a wall.", Place(0.06f, 2));
        Ground();
        Wall(3);
        Hero(V(0, 0.7f), "run", V(3, 0)).transform.localScale = V(1, 0.5f, 1);
        Walking("under_parent", 2, "A character under a plain parent that is turned 90 degrees and moved walks along +x.");
        Ground();
        var parent = Thing("Parent", V(2, 0, 1), V(0, 90, 0));
        var hero = Hero(V(0, 1.08f), "run", V(3, 0));
        hero.transform.SetParent(parent.transform, false);
        Walking("under_scaled_parent", 2, "A character under a plain parent scaled 2 walks at a wall.", Place(0.06f, 2));
        Ground();
        Wall(6);
        parent = Thing("Parent", V(1, 0));
        parent.transform.localScale = V(2, 2, 2);
        hero = Hero(V(0, 1.1f), "run", V(4, 0));
        hero.transform.SetParent(parent.transform, false);
        Walking("two", 2, "Two characters walk at each other.", Place(0.1f, 2));
        Ground();
        Hero(V(-2, 1.08f), "run", V(2, 0));
        var other = Thing("Other", V(2, 1.08f));
        other.AddComponent<CharacterController>();
        Watch(Script(other, "Walker", "run", V(-2, 0)), Told);
        Walking("onto_other", 2, "A character walks at one that stands.", Place(0.08f, 2));
        Ground();
        Hero(V(-2, 1.08f), "run", V(2, 0));
        other = Thing("Other", V(1, 1.08f, 0.2f));
        other.AddComponent<CharacterController>();
        Watch(Script(other, "Walker"), Told);
        Walking("into_body", 2, "A character walks at a dynamic box: Unity's pushes nothing by itself.", Place(0.06f, 2));
        Ground();
        Watch(Body(Box("Box", V(2, 0.5f), Vector3.one)), "place");
        Hero(V(0, 1.08f), "run", V(3, 0));
        Walking("onto_body", 2, "A character jumps on a dynamic box and stands on it.", Place(0.08f, 3), Flag(3));
        Ground();
        Watch(Body(Box("Box", V(2, 0.4f), V(2, 0.8f, 2)), 50), "place");
        Hero(V(0, 1.08f), "run", V(2, 0), "until", 50, "jump", 15, "jumpSpeed", 5.5f);
        Walking("hit_by_body", 2, "A ball flies at a character that stands.", Place(0.15f, 3));
        Ground();
        Watch(Script(Body(Ball("Ball", V(-4, 1), 0.3f), 1, false), "Spinner", "speed", V(6, 0)), "place");
        Hero(V(0, 1.08f));
        Walking("on_platform", 3, "A character stands on a kinematic platform that goes up and down.", Place(0.08f, 3), Flag(10));
        Script(Body(Box("Lift", V(0, -0.25f), V(3, 0.5f, 3)), 1, false, true), "Carrier", "way", V(0, 2));
        Hero(V(0, 1.08f));
        Walking("on_platform_sideways", 3, "A character stands on a kinematic platform that goes sideways: Unity doesn't take it along.", Place(0.08f, 3), Flag(3));
        Script(Body(Box("Platform", V(0, -0.25f), V(8, 0.5f, 3)), 1, false, true), "Carrier", "way", V(2, 0));
        Hero(V(0, 1.08f));
        Walking("crushed", 2, "A wall that a kinematic body moves comes at a character that stands.", Place(0.15f, 3));
        Ground();
        Script(Body(Box("Wall", V(-4, 1), V(1, 2, 3)), 1, false, true), "Carrier", "way", V(6, 0));
        Hero(V(0, 1.08f));
        Walking("trigger", 2, "A character walks through a trigger, which counts it, as it counts the trigger.", Count(4), Word(4));
        Ground();
        Watch(Script(Trigger(Box("Zone", V(2, 1.5f), V(1, 1, 1))), "Listener"), "cameIn wentOut said");
        hero = Hero(V(0, 1.08f), "run", V(3, 0));
        Watch(Script(hero, "Listener"), "cameIn wentOut");
        Walking("layers", 2, "A character of layer Ghost walks through a wall of Default, on a floor of Ghost.");
        Layer(Ground(), Ghost);
        Wall(2);
        Layer(Hero(V(0, 1.08f), "run", V(3, 0)), Ghost);
        Walking("with_collider", 2, "A character that has a capsule collider too walks at a wall.", Place(0.06f, 2));
        Ground();
        Wall(3);
        Hero(V(0, 1.08f), "run", V(3, 0)).AddComponent<CapsuleCollider>().height = 2;
        Walking("simple_move", 2, "A character walks by SimpleMove, off a ledge.", Place(0.2f, 3), Flag(3));
        Ground();
        Box("Ledge", V(-2, 1), V(6, 2, 4));
        hero = Thing("Hero", V(-1, 3.08f));
        hero.AddComponent<CharacterController>();
        Watch(Script(hero, "SimpleWalker", "run", V(2, 0)), "place grounded speed");
        Walking("turns", 3, "A character turns by transform.Rotate and walks along transform.forward, as a tank does.");
        Ground();
        hero = Thing("Hero", V(0, 1.08f));
        hero.AddComponent<CharacterController>();
        Watch(Script(hero, "TankWalker"), "place turn speed");
        Walking("crouches", 3, "A character crouches under a beam: its height and center change, and change back.", Place(0.06f, 2));
        Ground();
        Box("Beam", V(3, 1.9f), V(1, 1, 4));
        hero = Thing("Hero", V(0, 1.08f));
        hero.AddComponent<CharacterController>();
        Watch(Script(hero, "Croucher"), "place height");
        Walking("teleported", 2, "A character is put elsewhere by transform.position with its controller off for it.");
        Ground();
        hero = Thing("Hero", V(0, 1.08f));
        hero.AddComponent<CharacterController>();
        Watch(Script(hero, "Respawner", "off", true), "place grounded");
        Walking("teleported_plain", 2, "A character is put elsewhere by transform.position alone, as most first try.");
        Ground();
        hero = Thing("Hero", V(0, 1.08f));
        hero.AddComponent<CharacterController>();
        Watch(Script(hero, "Respawner", "off", false), "place grounded");
        Walking("pushes", 2, "A character pushes what it hits by OnControllerColliderHit, as Unity's page does.", Place(0.15f, 3));
        Ground();
        Watch(Body(Ball("Ball", V(2, 0.5f))), "place");
        hero = Thing("Hero", V(0, 1.08f));
        hero.AddComponent<CharacterController>();
        Watch(Script(hero, "Shover"), "place hits");
        Walking("off_in_inspector", 1, "A character whose controller is off in the Inspector: its Move does nothing.");
        Ground();
        Hero(V(0, 3), "run", V(3, 0)).GetComponent<CharacterController>().enabled = false;
        Walking("reads", 1, "What a controller says of itself.");
        Ground();
        hero = Thing("Hero", V(0, 1.08f));
        hero.AddComponent<CharacterController>();
        Watch(Script(hero, "ControllerReader"), "height radius slope step skin center speed");
        Walking("min_move", 1, "A character whose Min Move Distance is 0.05 moves 2 cm a tick: Unity leaves those out.");
        Ground();
        hero = Hero(V(0, 1.08f), "run", V(1, 0), "gravity", 0f);
        hero.GetComponent<CharacterController>().minMoveDistance = 0.05f;
    }
}
