// What a normal game has beside physics and animation: pursuit, numbers, curves, data, guns, doors, coins, pools and cars
using System.Linq;
using EngineAgainstMatch;
using UnityEngine;

public class Games : CasesGame
{
    protected override void Make()
    {
        var hows = new[] { "move_towards", "lerp", "smooth_damp", "slerp", "rotate_towards", "smooth_damp_angle", "vector_rotate_towards", "rotation_lerp", "behind", "transform_point" };
        foreach (var kind in new[] { "none", "tilted", "turned_uneven" })
        {
            for (var how = 0; how < hows.Length; how++)
            {
                Scenario($"follows/{hows[how]}{(kind == "none" ? "" : "_" + kind)}", 1.2f, $"One goes after another that moves, by {hows[how].Replace('_', ' ')}{(kind == "none" ? "" : ", under a plain parent that is " + kind.Replace('_', ' '))}.", Place(0.06f), Turn(2));
                After(0.1f);
                var target = Script(Thing("Target", V(3, 1, 4), V(0, 30, 0)), "Mover", "move", V(-3, 0, 1), "turn", V(0, 90, 0));
                Watch(Script(Thing("It", V(0, 0, 0), V(0, 0, 0), Parent(kind)), "Follow", "target", target, "how", how), "place turn");
            }
        }
        Scenario("numbers/mathf", 1, "Mathf's functions, for numbers from -2 to 3.", Number(0.0005f));
        Watch(Script(Thing("It"), "Maths"), "round floor ceil cast power next flags steps angles wholes lines curves noise others");
        Scenario("numbers/vectors", 1, "Vector3's and Vector2's functions.", Number(0.001f));
        Watch(Script(Thing("It"), "Vectors"), "angles cross project plane reflect clamped slerp scaled least nothing two unclamped");
        Scenario("numbers/quaternions", 1, "Quaternion's functions.", Number(0.002f));
        Watch(Script(Thing("It"), "Turns"), "turned euler axis between look back lerp slerp times angles flat");
        Scenario("numbers/curves", 1, "Animation curves: eased, looped, there and back, and weighted, before and after their keys.", Number(0.002f));
        AnimationCurve Of(WrapMode mode) => new AnimationCurve(new Keyframe(0, 0, 0, 2), new Keyframe(0.5f, 1, -1, 1), new Keyframe(1, 0.5f, 0, 0)) { preWrapMode = mode, postWrapMode = mode };
        var weighted = new AnimationCurve(new Keyframe(0, 0, 0, 3, 0, 0.7f), new Keyframe(1, 1, 0, 0, 0.2f, 0)) { preWrapMode = WrapMode.ClampForever, postWrapMode = WrapMode.ClampForever };
        var keys = weighted.keys;
        keys[0].weightedMode = WeightedMode.Out;
        keys[1].weightedMode = WeightedMode.In;
        weighted.keys = keys;
        Watch(Script(Thing("It"), "Curved", "looped", Of(WrapMode.Loop), "bounced", Of(WrapMode.PingPong), "weighted", weighted), "ease loop bounce weigh");

        foreach (var kind in new[] { "none", "turned" })
        {
            Scenario($"games/gun{(kind == "none" ? "" : "_under_parent")}", 2, "A gun of a ScriptableObject fires bullets of a prefab at a target, which is hurt.", Count(3), Flag(3));
            var bullet = Prefab(Script(Body(Trigger(Ball("Bullet", V(0, 0), 0.1f)), 1, false), "Shot"));
            var gun = Thing("Gun", V(0, 1, 0), default, Parent(kind));
            Watch(Script(gun, "Gun", "weapon", Data("Weapon", "Rifle", "speed", 12f, "cooldown", 0.15f, "damage", 3), "prefab", bullet, "muzzle", Thing("Muzzle", V(0, 0, 1), default, gun)), "shots");
            Watch(Script(Box("Target", kind == "none" ? V(0, 1, 6) : V(7, 1, 0), V(1, 2, 1)), "Health", "hp", 100), "hp hits on");
        }
        Scenario("games/safe_after_a_hit", 2, "A target that can't be hurt for 0.4 s after a hit, and is turned off as it falls.", Count(3), Flag(3));
        var shot = Prefab(Script(Body(Trigger(Ball("Bullet", V(0, 0), 0.1f)), 1, false), "Shot"));
        var rifle = Thing("Gun", V(0, 1, 0));
        Script(rifle, "Gun", "weapon", Data("Weapon", "Rifle", "speed", 12f, "spread", new float[] { 0 }), "prefab", shot, "muzzle", Thing("Muzzle", V(0, 0, 1), default, rifle));
        Watch(Script(Box("Target", V(0, 1, 6), V(1, 2, 1)), "Health", "hp", 3, "safe", 0.4f), "hp hits deaths safeNow on");
        foreach (var tagged in new[] { true, false })
        {
            Scenario($"games/door{(tagged ? "" : "_for_all")}", 2.5f, $"A door opens as a ball rolls into its trigger, and shuts behind it. It {(tagged ? "asks for the ball's tag" : "takes whatever enters, and the floor and its own leaf are in it from the start")}.", Place(0.25f, 4), Count(3));
            Ground();
            var door = Trigger(Box("Door", V(0, 1), V(4, 2, 2)));
            var leaf = Watch(Box("Leaf", V(0, 0), V(0.2f, 2, 2), default, door), "place");
            Watch(Script(door, "Door", "leaf", leaf, "taggedOnly", tagged), "inside");
            var visitor = Watch(Script(Body(Ball("Ball", V(-5, 0.5f))), "Spinner", "speed", V(3, 0, 0)), "place");
            visitor.tag = "Coin";
        }
        Scenario("games/coins", 2, "A ball rolls over coins and picks them up.", Count(2), Flag(2));
        Ground();
        for (var i = 0; i < 4; i++)
        {
            var coin = Watch(Trigger(Ball("Coin" + i, V(i, 0.5f), 0.2f)), "on");
            if (i != 2) coin.tag = "Coin";
        }
        Watch(Script(Script(Body(Ball("Ball", V(-2, 0.5f))), "Collector"), "Spinner", "speed", V(4, 0, 0)), "coins");
        Scenario("games/coins_of_prefabs", 2, "The same with coins of a prefab, whose script is on them.", Count(2), Flag(2));
        Ground();
        var made = Trigger(Ball("Coin", V(0, 0), 0.2f));
        made.tag = "Coin";
        var prefab = Prefab(Script(made, "Mover", "turn", V(0, 90, 0)));
        for (var i = 0; i < 4; i++) Watch(Instance(prefab, "Coin" + i, V(i, 0.5f)), "on");
        Watch(Script(Script(Body(Ball("Ball", V(-2, 0.5f))), "Collector"), "Spinner", "speed", V(4, 0, 0)), "coins");
        Scenario("games/elevator", 4, "An elevator goes along the points of a list, with a box on it.", Place(0.1f, 3), Count(2));
        var points = new[] { V(0, 0), V(0, 2), V(0, -1) }.Select((p, i) => Thing("Point" + i, p)).ToArray();
        Watch(Script(Body(Box("Elevator", V(0, 0), V(3, 0.5f, 3)), 1, false, true), "Elevator", "points", points), "place at");
        Watch(Body(Box("Box", V(0, 0.76f), V(1, 1, 1))), "place");
        Scenario("games/spawner", 1.5f, "A spawner keeps at most three alive, by InvokeRepeating and a List.", Count(1));
        Watch(Script(Thing("Spawner", V(1, 2)), "Spawner", "prefab", Prefab(Script(Thing("Enemy"), "Health", "hp", 30))), "made alive");
        Scenario("games/pool", 3, "Balls of a pool are thrown, turned off as they fall, and used again.", Place(0.3f, 4), Count(3), Flag(3));
        var balls = new[] { 0, 1, 2 }.Select(i => Body(Ball("Ball" + i, V(0, 0), 0.2f))).ToArray();
        foreach (var ball in balls)
        {
            ball.SetActive(false);
            Watch(ball, "on");
        }
        Watch(Script(Thing("Pool", V(0, 1)), "Pool", "balls", balls), "thrown on");
        Scenario("games/brain", 3, "An enemy of an enum, a switch, a Dictionary and LINQ hunts the nearest.", Count(2), Word(2));
        var prey = new[] { V(3, 0, 0), V(-2, 0, 1), V(0, 0, 4) }.Select((p, i) => Watch(Thing("Prey" + i, p), "on")).ToArray();
        Watch(Script(Thing("Enemy"), "Brain", "prey", prey), "place feeling ate kinds words");

        Scenario("games/nearest_by_linq", 0.4f, "Where, OrderBy and FirstOrDefault over a list of Transforms, by whether each is on.");
        prey = new[] { V(3, 0, 0), V(-2, 0, 1), V(0, 0, 1) }.Select((p, i) => Thing("Prey" + i, p)).ToArray();
        prey[2].SetActive(false);
        Watch(Script(Thing("Enemy"), "Hunter", "prey", prey), "at");
        Scenario("games/nearest_kept", 0.4f, "The same, kept in a field.");
        Watch(Script(Thing("Enemy"), "Chooses", "prey", new[] { V(3, 0, 0), V(-2, 0, 1) }.Select((p, i) => Thing("Prey" + i, p)).ToArray()), "at");
        Scenario("numbers/remainder", 0.5f, "A float's %.", Number(0.001f));
        Watch(Script(Thing("It"), "Remainder"), "left");
        Scenario("numbers/perlin", 0.5f, "Mathf.PerlinNoise.", Number(0.001f));
        Watch(Script(Thing("It"), "Noise"), "noise");

        void Drive(string name, string says, params object[] values)
        {
            Scenario("games/" + name, 4, says, Place(0.4f, 4), Turn(4, 4), Flag(6));
            Ground();
            var car = Body(Box("Car", V(-10, 1), V(1.6f, 0.5f, 3.6f), V(0, 90, 0)), 1200);
            var at = new[] { ("frontLeft", V(-0.8f, 0, 1.3f)), ("frontRight", V(0.8f, 0, 1.3f)), ("rearLeft", V(-0.8f, 0, -1.3f)), ("rearRight", V(0.8f, 0, -1.3f)) };
            var wheels = at.SelectMany(w =>
            {
                var wheel = Thing(w.Item1, w.Item2, default, car);
                var its = wheel.AddComponent<WheelCollider>();
                its.radius = 0.35f;
                its.suspensionDistance = 0.3f;
                return new object[] { w.Item1, wheel };
            });
            Watch(Script(car, "Car", values.Concat(wheels).ToArray()), "place turn grounded");
        }

        Drive("car_stands", "A car of WheelColliders is let fall and stands.", "motor", 0f, "turnFrom", 1000f, "gasUntil", 1000f);
        Drive("car_drives", "It drives straight on, and brakes.", "turnFrom", 1000f);
        Drive("car_turns", "It drives, turns and brakes.");
    }
}
