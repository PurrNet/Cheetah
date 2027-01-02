using System.Collections.Generic;
using System.IO;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard2D.Editor
{
    // How the 2D physics project's scene and its three settings were made, through Unity's own API:
    // Unity's own Rigidbody2D and 2D colliders, which purr bakes into the simulation's 2D
    // physics, on objects with no script of the game's, each beside a twin that UnityOnlyPhysics keeps Unity's, which
    // the tests hold the simulation against. Run again in a batch editor and commit what it writes:
    //   node unity/tests/run.mjs --project unity/Physics2D --setup --editor <Unity executable> --purr <purr> --work <folder>
    public static class Setup
    {
        const string ScenePath = "Assets/Scenes/Physics2D.unity";
        const int Ledge = 8;

        // The scene's objects are made with Unity's own Rigidbody2D and joints, a rig and the twin that stays Unity's by
        // the same lines; before the scene is saved, each that no UnityOnlyPhysics keeps Unity's is made the package's
        // of its name (PurrRigidbody2D, PurrHingeJoint2D...), with its values: the match's bodies are those
        internal static void Simulated(UnityEngine.SceneManagement.Scene scene)
        {
            PurrBodies.MakeSimulated(scene.GetRootGameObjects());
        }

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();

            // What the match reads of the project's settings: a tick every 0.025 seconds, 40 a second, a gravity of 12
            // down and a bounce threshold of 2, none of them Unity's default (0.02, 9.81 and 1) nor the Box2D package's
            // (10 and 1), so a test that sees them sees what purr read
            Time.fixedDeltaTime = 0.025f;
            Physics2D.gravity = new Vector2(0, -12);
            Physics2D.bounceThreshold = 2;
            // A layer of the project's, Ledge, 8, whose 2D colliders and Default's pass each other by (Physics 2D's Layer
            // Collision Matrix), which purr bakes into every 2D collider's filter and declares for the game's code
            var tags = new SerializedObject(AssetDatabase.LoadAllAssetsAtPath("ProjectSettings/TagManager.asset")[0]);
            tags.FindProperty("layers").GetArrayElementAtIndex(Ledge).stringValue = "Ledge";
            tags.ApplyModifiedPropertiesWithoutUndo();
            Physics2D.IgnoreLayerCollision(0, Ledge);
            foreach (var path in new[] { "ProjectSettings/TimeManager.asset", "ProjectSettings/Physics2DSettings.asset", "ProjectSettings/TagManager.asset" })
            {
                foreach (var setting in AssetDatabase.LoadAllAssetsAtPath(path)) EditorUtility.SetDirty(setting);
            }

            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            // A floor whose top is at y = 0: a BoxCollider2D scaled 20 wide, and no Rigidbody2D, so scenery
            var floor = new GameObject("Floor");
            floor.transform.localPosition = new Vector3(0, -0.5f, 0);
            floor.transform.localScale = new Vector3(20, 1, 1);
            floor.AddComponent<BoxCollider2D>();
            // A ball a meter across, 10 meters up: it falls for over a second, and rests with its center half a meter
            // above the floor. Beside it the same ball that UnityOnlyPhysics keeps Unity's, which Unity's own 2D physics
            // drops onto the floor's collider. Each keeps what its landing's OnCollisionEnter2D was handed: the
            // simulation's (Lander2D, marked) and Unity's own (Landing2D, plain C#)
            foreach (var (name, x) in new[] { ("Ball", 0f), ("UnityBall", 5f) })
            {
                var ball = new GameObject(name);
                ball.transform.localPosition = new Vector3(x, 10, 0);
                ball.AddComponent<CircleCollider2D>();
                ball.AddComponent<Rigidbody2D>();
                if (name == "UnityBall")
                {
                    ball.AddComponent<UnityOnlyPhysics>();
                    ball.AddComponent<Yard2D.Landing2D>();
                }
                else
                    ball.AddComponent<Yard2D.Lander2D>();
            }
            // A coin the ball falls through: a BoxCollider2D a meter wide that's a trigger, with no Rigidbody2D (a static
            // sensor), about (0.75, 5), across the ball's right side, clear of the rays straight down at x 0 and 3 the
            // tests cast. Its OnTriggerEnter2D and OnTriggerExit2D are the simulation's (Coin2D)
            var coin = new GameObject("Coin2D");
            coin.transform.localPosition = new Vector3(0.75f, 5, 0);
            coin.AddComponent<BoxCollider2D>().isTrigger = true;
            coin.AddComponent<Yard2D.Coin2D>();
            // A statue with a PolygonCollider2D as Unity adds one, a pentagon: scenery of the simulation's
            var statue = new GameObject("Statue");
            statue.transform.localPosition = new Vector3(8, 0, 0);
            statue.AddComponent<PolygonCollider2D>();
            // A one-way platform high over the yard (a PlatformEffector2D, its BoxCollider2D Used By Effector) with Use One
            // Way Grouping
            var oneWay = new GameObject("OneWay");
            oneWay.transform.localPosition = new Vector3(-30, 20, 0);
            oneWay.transform.localScale = new Vector3(4, 0.5f, 1);
            oneWay.AddComponent<BoxCollider2D>().usedByEffector = true;
            oneWay.AddComponent<PlatformEffector2D>().useOneWayGrouping = true;
            // A ramp 10 meters long rising 30 degrees toward +x, and a crate a meter wide on it, turned as the ramp is,
            // 2 meters up the ramp from its middle: with friction 0.4 (Unity's default, which the bake writes) it
            // slides down at g (sin 30 - 0.4 cos 30), 1.84 meters a second each second. Beside them the same ramp and
            // crate that UnityOnlyPhysics keeps Unity's
            foreach (var (name, x) in new[] { ("", -8f), ("Unity", 14f) })
            {
                var turn = Quaternion.Euler(0, 0, 30);
                var ramp = new GameObject(name + "Ramp");
                ramp.transform.localPosition = new Vector3(x, 3, 0);
                ramp.transform.localRotation = turn;
                ramp.transform.localScale = new Vector3(10, 0.5f, 1);
                ramp.AddComponent<BoxCollider2D>();
                var crate = new GameObject(name + "Crate");
                // A hair above the ramp, so the two don't start in each other
                crate.transform.localPosition = ramp.transform.localPosition + turn * new Vector3(2, 0.25f + 0.5f + 0.02f, 0);
                crate.transform.localRotation = turn;
                crate.AddComponent<BoxCollider2D>();
                crate.AddComponent<Rigidbody2D>();
                if (name != "Unity") continue;
                ramp.AddComponent<UnityOnlyPhysics>();
                crate.AddComponent<UnityOnlyPhysics>();
            }
            // A box a meter wide of 2 kilograms that floats (its Rigidbody2D has no gravity), high over the yard, which
            // the game's own code pushes and turns when a test tells it to (Kicker2D: its Rigidbody2D in simulated
            // code); the test pushes a twin that UnityOnlyPhysics keeps Unity's, which it makes itself
            var kicked = new GameObject("Kicked");
            kicked.transform.localPosition = new Vector3(-14, 8, 0);
            kicked.AddComponent<BoxCollider2D>();
            var floating = kicked.AddComponent<Rigidbody2D>();
            floating.useAutoMass = false;
            floating.mass = 2;
            floating.gravityScale = 0;
            // No damping either, so what a twist gave it is what it turns at however many steps later it's read
            floating.angularDamping = 0;
            kicked.AddComponent<Yard2D.Kicker2D>();
            // Another floating box of 2 kilograms, with no script and an angular damping of a quarter, and what pulls
            // it through a Rigidbody2D the Inspector gave it, the box's (Tugger2D: another object's Rigidbody2D in
            // simulated code, a reference to its entity)
            var tugged = new GameObject("Tugged");
            tugged.transform.localPosition = new Vector3(-22, 12, 0);
            tugged.AddComponent<BoxCollider2D>();
            var pulled = tugged.AddComponent<Rigidbody2D>();
            pulled.useAutoMass = false;
            pulled.mass = 2;
            pulled.gravityScale = 0;
            pulled.angularDamping = 0.25f;
            var tugger = new GameObject("Tugger");
            tugger.transform.localPosition = new Vector3(-22, 10, 0);
            tugger.AddComponent<Yard2D.Tugger2D>(); // (its `target` is the Tugged box's body: Simulated, below)
            // Static scenery far to the yard's right, which the game's Looker2D asks about with Unity's Physics2D in
            // simulated code: a shelf 4 by 1 on Default about (40, 0), a ledge 2 by 1 on Ledge about (40, 2), a gate 1 by
            // 2 that's a trigger about (44, 6), and a wall 1 by 4 about (48, 6). The Looker2D is at (40, 6), its
            // LayerMask Default alone
            foreach (var (name, place, size, layer, trigger) in new[]
                     {
                         ("Shelf", new Vector2(40, 0), new Vector2(4, 1), 0, false), ("Ledge", new Vector2(40, 2), new Vector2(2, 1), Ledge, false),
                         ("Gate", new Vector2(44, 6), new Vector2(1, 2), 0, true), ("Wall", new Vector2(48, 6), new Vector2(1, 4), 0, false),
                     })
            {
                var item = new GameObject(name) { layer = layer };
                item.transform.localPosition = place;
                item.transform.localScale = new Vector3(size.x, size.y, 1);
                item.AddComponent<BoxCollider2D>().isTrigger = trigger;
            }
            var looker = new GameObject("Looker2D");
            looker.transform.localPosition = new Vector3(40, 6, 0);
            looker.AddComponent<Yard2D.Looker2D>().shelf = 1;

            // What a platformer has next, each beside a twin UnityOnlyPhysics keeps Unity's:
            // a ball of a bouncy PhysicsMaterial2D (Bounciness 0.8) dropped 5.5 meters onto a floor of its own, about
            // (70, -0.5) and 30 wide
            Directory.CreateDirectory("Assets/Materials");
            var bouncy = new PhysicsMaterial2D("Bouncy") { bounciness = 0.8f, friction = 0.4f };
            AssetDatabase.CreateAsset(bouncy, "Assets/Materials/Bouncy.physicsMaterial2D");
            var slippery = new PhysicsMaterial2D("Slippery") { bounciness = 0, friction = 0.1f };
            AssetDatabase.CreateAsset(slippery, "Assets/Materials/Slippery.physicsMaterial2D");
            var bounceFloor = new GameObject("BounceFloor");
            bounceFloor.transform.localPosition = new Vector3(70, -0.5f, 0);
            bounceFloor.transform.localScale = new Vector3(30, 1, 1);
            bounceFloor.AddComponent<BoxCollider2D>();
            foreach (var (name, x) in new[] { ("Bouncy", 62f), ("UnityBouncy", 78f) })
            {
                var ball = new GameObject(name);
                ball.transform.localPosition = new Vector3(x, 6, 0);
                ball.AddComponent<CircleCollider2D>().sharedMaterial = bouncy;
                ball.AddComponent<Rigidbody2D>();
                if (name == "UnityBouncy") ball.AddComponent<UnityOnlyPhysics>();
            }
            // A cup, a static PolygonCollider2D shaped as a U (two meters across inside, its floor a meter thick), with a
            // block of a PolygonCollider2D falling into it, whose bottom comes to rest on the cup's floor inside; and a
            // frame, a square of 4 with a square hole of 2 in it, which its paths make, with a ball inside the hole that
            // falls onto the hole's bottom. Each about (90, 0), the twins about (100, 0)
            foreach (var (prefix, x) in new[] { ("", 90f), ("Unity", 100f) })
            {
                var cup = new GameObject(prefix + "Cup");
                cup.transform.localPosition = new Vector3(x, 0, 0);
                cup.AddComponent<PolygonCollider2D>().points = new[]
                {
                    new Vector2(0, 0), new Vector2(4, 0), new Vector2(4, 3), new Vector2(3, 3), new Vector2(3, 1), new Vector2(1, 1),
                    new Vector2(1, 3), new Vector2(0, 3),
                };
                var block = new GameObject(prefix + "CupBlock");
                block.transform.localPosition = new Vector3(x + 2, 6, 0);
                block.AddComponent<PolygonCollider2D>().points = new[]
                {
                    new Vector2(-0.5f, -0.5f), new Vector2(0.5f, -0.5f), new Vector2(0.5f, 0.5f), new Vector2(-0.5f, 0.5f),
                };
                block.AddComponent<Rigidbody2D>();
                var frame = new GameObject(prefix + "Frame");
                frame.transform.localPosition = new Vector3(x, 10, 0);
                var paths = frame.AddComponent<PolygonCollider2D>();
                paths.pathCount = 2;
                paths.SetPath(0, new[] { new Vector2(0, 0), new Vector2(4, 0), new Vector2(4, 4), new Vector2(0, 4) });
                paths.SetPath(1, new[] { new Vector2(1, 1), new Vector2(3, 1), new Vector2(3, 3), new Vector2(1, 3) });
                var held = new GameObject(prefix + "FrameBall");
                held.transform.localPosition = new Vector3(x + 2, 12, 0);
                held.transform.localScale = new Vector3(0.8f, 0.8f, 1);
                held.AddComponent<CircleCollider2D>();
                held.AddComponent<Rigidbody2D>();
                if (prefix == "") continue;
                foreach (var item in new[] { cup, block, frame, held }) item.AddComponent<UnityOnlyPhysics>();
            }
            // A slope of an EdgeCollider2D falling 30 degrees toward +x for 10 meters and flat for 6 after it, and a crate a
            // meter wide on it 3 meters down from its top, turned as it is, of a slippery material (Friction 0.1) against
            // the slope's none (Unity's default, 0.4): it slides down by the two mixed, Mean's square root of 0.04, 0.2 (an
            // Average would be 0.25). About (120, 0), the twins about (140, 0)
            var down = Quaternion.Euler(0, 0, -30);
            var top = new Vector2(0, 10 * Mathf.Tan(30 * Mathf.Deg2Rad));
            foreach (var (prefix, x) in new[] { ("", 120f), ("Unity", 140f) })
            {
                var slope = new GameObject(prefix + "Slope");
                slope.transform.localPosition = new Vector3(x, 0, 0);
                slope.AddComponent<EdgeCollider2D>().points = new[] { top, new Vector2(10, 0), new Vector2(16, 0) };
                var crate = new GameObject(prefix + "SlopeCrate");
                Vector2 along = down * Vector2.right, up = down * Vector2.up;
                crate.transform.localPosition = (Vector2)slope.transform.localPosition + top + along * 3 + up * (0.5f + 0.02f);
                crate.transform.localRotation = down;
                crate.AddComponent<BoxCollider2D>().sharedMaterial = slippery;
                crate.AddComponent<Rigidbody2D>();
                if (prefix == "") continue;
                slope.AddComponent<UnityOnlyPhysics>();
                crate.AddComponent<UnityOnlyPhysics>();
            }
            // A crate a meter wide on a platform 4 wide whose top is at y = 0, which drops through it as its Dropper2D
            // turns its Collider2D off, and lands on a floor whose top is 10 meters under once it's turned on again.
            // Its twin, which UnityOnlyPhysics keeps Unity's, does the same in plain C#
            // (Dropping2D). About (200, 0), the twins about (220, 0)
            foreach (var (prefix, x) in new[] { ("", 200f), ("Unity", 220f) })
            {
                var platform = new GameObject(prefix + "DropPlatform");
                platform.transform.localPosition = new Vector3(x, -0.5f, 0);
                platform.transform.localScale = new Vector3(4, 1, 1);
                platform.AddComponent<BoxCollider2D>();
                var under = new GameObject(prefix + "DropFloor");
                under.transform.localPosition = new Vector3(x, -10.5f, 0);
                under.transform.localScale = new Vector3(8, 1, 1);
                under.AddComponent<BoxCollider2D>();
                var dropper = new GameObject(prefix + "Dropper");
                dropper.transform.localPosition = new Vector3(x, 0.5f + 0.02f, 0);
                dropper.AddComponent<BoxCollider2D>();
                dropper.AddComponent<Rigidbody2D>();
                if (prefix == "")
                {
                    dropper.AddComponent<Yard2D.Dropper2D>();
                    continue;
                }
                dropper.AddComponent<Yard2D.Dropping2D>();
                foreach (var item in new[] { platform, under, dropper }) item.AddComponent<UnityOnlyPhysics>();
            }
            // A one-way platform (a PlatformEffector2D as Unity adds one, its BoxCollider2D Used By Effector) 4 wide and
            // half a meter thick whose top is 3.25 over a floor's, and a crate a meter wide under it that its Jumper2D
            // sends up at 10 meters a second on its 20th tick: it rises 4.2 meters, past the platform, and lands on it.
            // Beside them a wall a meter wide and 4 tall, one-way to its left (Rotational
            // Offset 90 turns its up to -x), and a crate right of it that its Jumper2D sends left at 8 meters a second,
            // which goes through the wall and slides on (friction 0.4, 6.7 meters in all). The twins, which
            // UnityOnlyPhysics keeps Unity's, do the same in plain C# (Jumping2D). About (300, 0), the twins about (330, 0)
            foreach (var (prefix, x) in new[] { ("", 300f), ("Unity", 330f) })
            {
                var ground = new GameObject(prefix + "JumpFloor");
                ground.transform.localPosition = new Vector3(x + 3, -0.5f, 0);
                ground.transform.localScale = new Vector3(20, 1, 1);
                ground.AddComponent<BoxCollider2D>();
                var platform = new GameObject(prefix + "JumpPlatform");
                platform.transform.localPosition = new Vector3(x, 3, 0);
                platform.transform.localScale = new Vector3(4, 0.5f, 1);
                platform.AddComponent<BoxCollider2D>().usedByEffector = true;
                platform.AddComponent<PlatformEffector2D>();
                var wall = new GameObject(prefix + "JumpWall");
                wall.transform.localPosition = new Vector3(x + 6, 2, 0);
                wall.transform.localScale = new Vector3(1, 4, 1);
                wall.AddComponent<BoxCollider2D>().usedByEffector = true;
                wall.AddComponent<PlatformEffector2D>().rotationalOffset = 90;
                var jumper = new GameObject(prefix + "Jumper");
                jumper.transform.localPosition = new Vector3(x, 0.5f + 0.02f, 0);
                jumper.AddComponent<BoxCollider2D>();
                jumper.AddComponent<Rigidbody2D>().constraints = RigidbodyConstraints2D.FreezeRotation;
                var walker = new GameObject(prefix + "Walker");
                walker.transform.localPosition = new Vector3(x + 9, 0.5f + 0.02f, 0);
                walker.AddComponent<BoxCollider2D>();
                walker.AddComponent<Rigidbody2D>().constraints = RigidbodyConstraints2D.FreezeRotation;
                var left = new Vector2(-8, 0);
                if (prefix == "")
                {
                    jumper.AddComponent<Yard2D.Jumper2D>();
                    walker.AddComponent<Yard2D.Jumper2D>().jump = left;
                    continue;
                }
                jumper.AddComponent<Yard2D.Jumping2D>();
                walker.AddComponent<Yard2D.Jumping2D>().jump = left;
                foreach (var item in new[] { ground, platform, wall, jumper, walker }) item.AddComponent<UnityOnlyPhysics>();
            }
            // Joints, each rig with no script, about (400, 0) and the twins, which
            // UnityOnlyPhysics keeps Unity's, about (460, 0); every body a kilogram (Unity's default Mass):
            // - Swing: a bar 2 by 0.2 hinged to the world at its left end, which swings down;
            // - Limited: the same bar, its hinge's limits -10 to 30 degrees, which falls onto the one its turn reaches;
            // - Spinner: a disc hinged to the world at its middle whose motor turns it at 90 degrees a second;
            // - Pendulum: a ball 2 meters right of where a DistanceJoint2D holds it, which swings down on it;
            // - Roped: a ball a meter under where a DistanceJoint2D of 3, Max Distance Only, holds it, which falls 2;
            // - Sprung: a box a meter under where a SpringJoint2D of 1 (2 hertz, a damping ratio of 0.5) holds it;
            // - Welded: two boxes, the second 1.5 right of the first with a FixedJoint2D to it, falling onto a floor;
            // - Slid: a box on a SliderJoint2D to the world at 60 degrees, limited to -2 to 0, which slides down;
            // - Wheel: a disc a kinematic Axle holds on a WheelJoint2D (Unity's default suspension) whose motor turns it;
            // - Braked: a box falling with a FrictionJoint2D to the world of 5 newtons;
            // - Soft: a box with a FixedJoint2D to the world at its left edge, of 2 hertz and a damping ratio of 1, which
            //   turns down about that edge as far as its weight twists the weld, soft in its turn alone.
            foreach (var (prefix, x) in new[] { ("", 400f), ("Unity", 460f) })
            {
                var made = new System.Collections.Generic.List<GameObject>();
                GameObject Body(string name, Vector2 at, bool round)
                {
                    var o = new GameObject(prefix + name);
                    o.transform.localPosition = new Vector3(x + at.x, at.y, 0);
                    if (round) o.AddComponent<CircleCollider2D>().radius = 0.25f;
                    else o.AddComponent<BoxCollider2D>().size = name.StartsWith("Swing") || name.StartsWith("Limited") ? new Vector2(2, 0.2f) : new Vector2(0.5f, 0.5f);
                    o.AddComponent<Rigidbody2D>();
                    made.Add(o);
                    return o;
                }
                Body("Swing", new Vector2(1, 8), false).AddComponent<HingeJoint2D>().anchor = new Vector2(-1, 0);
                var limited = Body("Limited", new Vector2(5, 8), false).AddComponent<HingeJoint2D>();
                limited.anchor = new Vector2(-1, 0);
                limited.useLimits = true;
                limited.limits = new JointAngleLimits2D { min = -10, max = 30 };
                var spinner = Body("Spinner", new Vector2(9, 8), true).AddComponent<HingeJoint2D>();
                spinner.useMotor = true;
                spinner.motor = new JointMotor2D { motorSpeed = 90, maxMotorTorque = 1000 };
                var pendulum = Body("Pendulum", new Vector2(14, 8), true).AddComponent<DistanceJoint2D>();
                pendulum.autoConfigureConnectedAnchor = false;
                pendulum.connectedAnchor = new Vector2(x + 12, 8);
                pendulum.autoConfigureDistance = false;
                pendulum.distance = 2;
                var roped = Body("Roped", new Vector2(17, 7), true).AddComponent<DistanceJoint2D>();
                roped.autoConfigureConnectedAnchor = false;
                roped.connectedAnchor = new Vector2(x + 17, 8);
                roped.autoConfigureDistance = false;
                roped.distance = 3;
                roped.maxDistanceOnly = true;
                var sprung = Body("Sprung", new Vector2(20, 7), false).AddComponent<SpringJoint2D>();
                sprung.autoConfigureConnectedAnchor = false;
                sprung.connectedAnchor = new Vector2(x + 20, 8);
                sprung.autoConfigureDistance = false;
                sprung.distance = 1;
                sprung.frequency = 2;
                sprung.dampingRatio = 0.5f;
                var first = Body("Welded", new Vector2(23, 3), false);
                Body("WeldedTo", new Vector2(24.5f, 3), false).AddComponent<FixedJoint2D>().connectedBody = first.GetComponent<Rigidbody2D>();
                var floor2 = new GameObject(prefix + "WeldFloor");
                floor2.transform.localPosition = new Vector3(x + 24, -0.5f, 0);
                floor2.transform.localScale = new Vector3(6, 1, 1);
                floor2.AddComponent<BoxCollider2D>();
                made.Add(floor2);
                var slid = Body("Slid", new Vector2(29, 8), false).AddComponent<SliderJoint2D>();
                slid.autoConfigureConnectedAnchor = true; // Off by default for a SliderJoint2D, whose line would then pass the world's origin
                slid.autoConfigureAngle = false;
                slid.angle = 60;
                slid.useLimits = true;
                slid.limits = new JointTranslationLimits2D { min = -2, max = 0 };
                // A WheelJoint2D's line is fixed in its own body, as a car's chassis has it: the axle, kinematic, holds
                // the wheel a meter under it
                var axle = Body("Axle", new Vector2(33, 9), false);
                axle.GetComponent<Rigidbody2D>().bodyType = RigidbodyType2D.Kinematic;
                var wheel = axle.AddComponent<WheelJoint2D>();
                wheel.connectedBody = Body("Wheel", new Vector2(33, 8), true).GetComponent<Rigidbody2D>();
                wheel.anchor = new Vector2(0, -1);
                wheel.autoConfigureConnectedAnchor = false;
                wheel.connectedAnchor = Vector2.zero;
                wheel.useMotor = true;
                wheel.motor = new JointMotor2D { motorSpeed = 180, maxMotorTorque = 1000 };
                Body("Braked", new Vector2(37, 8), false).AddComponent<FrictionJoint2D>().maxForce = 5;
                var soft = Body("Soft", new Vector2(41, 8), false).AddComponent<FixedJoint2D>();
                soft.anchor = new Vector2(-0.25f, 0);
                soft.frequency = 2;
                soft.dampingRatio = 1;
                if (prefix == "") continue;
                foreach (var item in made) item.AddComponent<UnityOnlyPhysics>();
            }
            // Bodies sent to a place over a step (MovePosition, MoveRotation), each by its
            // Mover2D: a kinematic Platform 4 wide and 0.2 thick over a floor, sent 3 meters along x, with a Rider, a
            // crate half a meter wide on it that it takes along; a Lifted crate falling from 10 meters, sent a meter up;
            // a kinematic Sent box going 1 m/s along x, sent a meter up and turned a quarter; and a dynamic Swung box with
            // no gravity or damping, its collider a meter off its place, turned 22.5 degrees. The twins, which
            // UnityOnlyPhysics keeps Unity's, do the same in plain C# (Moving2D). About (500, 0), the twins about (540, 0)
            foreach (var (prefix, x) in new[] { ("", 500f), ("Unity", 540f) })
            {
                var ground = new GameObject(prefix + "MoveFloor");
                ground.transform.localPosition = new Vector3(x + 5, -0.5f, 0);
                ground.transform.localScale = new Vector3(20, 1, 1);
                ground.AddComponent<BoxCollider2D>();
                GameObject Moved(string name, Vector2 at, Vector2 size, bool kinematic, int kind)
                {
                    var o = new GameObject(prefix + name);
                    o.transform.localPosition = new Vector3(x + at.x, at.y, 0);
                    o.AddComponent<BoxCollider2D>().size = size;
                    o.AddComponent<Rigidbody2D>().bodyType = kinematic ? RigidbodyType2D.Kinematic : RigidbodyType2D.Dynamic;
                    if (kind < 0) return o;
                    if (prefix == "") o.AddComponent<Yard2D.Mover2D>().kind = kind;
                    else o.AddComponent<Yard2D.Moving2D>().kind = kind;
                    return o;
                }
                var moved = new[]
                {
                    ground,
                    Moved("Platform", new Vector2(0, 1), new Vector2(4, 0.2f), true, 0),
                    Moved("Rider", new Vector2(0, 1.35f), new Vector2(0.5f, 0.5f), false, -1),
                    Moved("Lifted", new Vector2(8, 10), new Vector2(0.5f, 0.5f), false, 1),
                    Moved("Sent", new Vector2(12, 2), new Vector2(1, 1), true, 2),
                    Moved("Swung", new Vector2(16, 4), new Vector2(0.5f, 0.5f), false, 3),
                };
                moved[5].GetComponent<BoxCollider2D>().offset = new Vector2(1, 0);
                moved[5].GetComponent<Rigidbody2D>().gravityScale = 0;
                moved[5].GetComponent<Rigidbody2D>().angularDamping = 0;
                if (prefix == "") continue;
                foreach (var item in moved) item.AddComponent<UnityOnlyPhysics>();
            }
            // Bodies pushed at a point and read where their weight is centered
            // (AddForceAtPosition, GetPointVelocity, GetRelativePointVelocity, centerOfMass, worldCenterOfMass), each by
            // its Pointer2D: boxes a meter across of a kilogram (Unity's Mass, no Auto Mass) with no gravity or damping,
            // 4 meters apart at y 5. PushedSide is pushed at its side at once, ForcedSide by a force, PushedShort, its
            // collider a meter off its place, at its place; Gauged, its collider a meter off its place, is set going and
            // turning; Paired has a circle 2 meters above its box; Turned, turned 10 degrees in the scene, has its rotation
            // set to 22.5 degrees by its code. The twins, which UnityOnlyPhysics keeps Unity's, do the same in plain C# (Pointing2D). About (580, 5),
            // the twins about (620, 5)
            foreach (var (prefix, x) in new[] { ("", 580f), ("Unity", 620f) })
            {
                GameObject Pointed(string name, int kind)
                {
                    var o = new GameObject(prefix + name);
                    o.transform.localPosition = new Vector3(x + 4 * kind, 5, 0);
                    if (kind == 5) o.transform.localRotation = Quaternion.Euler(0, 0, 10);
                    var box = o.AddComponent<BoxCollider2D>();
                    if (kind == 2 || kind == 3) box.offset = new Vector2(1, 0);
                    if (kind == 4)
                    {
                        var circle = o.AddComponent<CircleCollider2D>();
                        circle.radius = 0.5f;
                        circle.offset = new Vector2(0, 2);
                    }
                    var rb = o.AddComponent<Rigidbody2D>();
                    rb.gravityScale = 0;
                    rb.angularDamping = 0;
                    if (prefix == "") o.AddComponent<Yard2D.Pointer2D>().kind = kind;
                    else
                    {
                        o.AddComponent<Yard2D.Pointing2D>().kind = kind;
                        o.AddComponent<UnityOnlyPhysics>();
                    }
                    return o;
                }
                Pointed("PushedSide", 0);
                Pointed("ForcedSide", 1);
                Pointed("PushedShort", 2);
                Pointed("Gauged", 3);
                Pointed("Paired", 4);
                Pointed("Turned", 5);
            }
            // The ground check and its family (IsTouching, IsTouchingLayers, GetContacts): a
            // Grounded crate a meter across at rest on a floor 10 wide of the Default layer, a trigger 0.4 across on the
            // Water layer (4) over the crate's right side, the crate's Grounder2D asking on its 10th tick. The twins, which
            // UnityOnlyPhysics keeps Unity's, ask the same in plain C# (Grounding2D). About (700, 0), the twins about (740, 0)
            foreach (var (prefix, x) in new[] { ("", 700f), ("Unity", 740f) })
            {
                var ground = new GameObject(prefix + "GroundFloor");
                ground.transform.localPosition = new Vector3(x, -0.5f, 0);
                ground.AddComponent<BoxCollider2D>().size = new Vector2(10, 1);
                var crate = new GameObject(prefix + "Grounded");
                crate.transform.localPosition = new Vector3(x, 0.5f, 0);
                crate.AddComponent<BoxCollider2D>();
                crate.AddComponent<Rigidbody2D>();
                var water = new GameObject(prefix + "GroundWater") { layer = 4 };
                water.transform.localPosition = new Vector3(x + 0.4f, 0.5f, 0);
                var wet = water.AddComponent<BoxCollider2D>();
                wet.size = new Vector2(0.4f, 0.4f);
                wet.isTrigger = true;
                if (prefix == "")
                    crate.AddComponent<Yard2D.Grounder2D>();
                else
                {
                    crate.AddComponent<Yard2D.Grounding2D>();
                    foreach (var item in new[] { ground, crate, water }) item.AddComponent<UnityOnlyPhysics>();
                }
            }
            // The questions of a shape (OverlapPoint, ClosestPoint, Distance): a Probed box a
            // meter across, a kinematic body held still 3 over a floor 10 wide, with a child's circle a meter across 2 to
            // its right, a ball a meter across 5 to its right and a box over its left side by 0.2, the box's Prober2D
            // asking on its 3rd tick. The twins, which UnityOnlyPhysics keeps Unity's, ask the same in plain C#
            // (Probing2D). About (780, 0), the twins about (820, 0)
            foreach (var (prefix, x) in new[] { ("", 780f), ("Unity", 820f) })
            {
                var ground = new GameObject(prefix + "ProbeFloor");
                ground.transform.localPosition = new Vector3(x, -0.5f, 0);
                ground.AddComponent<BoxCollider2D>().size = new Vector2(10, 1);
                var probed = new GameObject(prefix + "Probed");
                probed.transform.localPosition = new Vector3(x, 3, 0);
                probed.AddComponent<BoxCollider2D>();
                probed.AddComponent<Rigidbody2D>().bodyType = RigidbodyType2D.Kinematic;
                var knob = new GameObject(prefix + "ProbeKnob");
                knob.transform.SetParent(probed.transform, false);
                knob.transform.localPosition = new Vector3(2, 0, 0);
                knob.AddComponent<CircleCollider2D>();
                var ball = new GameObject(prefix + "ProbeBall");
                ball.transform.localPosition = new Vector3(x + 5, 3, 0);
                ball.AddComponent<CircleCollider2D>();
                var over = new GameObject(prefix + "ProbeOver");
                over.transform.localPosition = new Vector3(x - 0.8f, 3, 0);
                over.AddComponent<BoxCollider2D>();
                if (prefix == "")
                    probed.AddComponent<Yard2D.Prober2D>();
                else
                {
                    probed.AddComponent<Yard2D.Probing2D>();
                    foreach (var item in new[] { ground, probed, knob, ball, over }) item.AddComponent<UnityOnlyPhysics>();
                }
            }
            // The casts of a collider's own shape (Cast of a collider and a body, a collider's
            // Raycast): a Caster, a kinematic body held still with a box a meter across 0.3 over it and a child's circle
            // half a meter across at (2, 0.3), before a trigger 0.2 wide at 3.5, a wall 0.2 wide on Ignore Raycast (2) at 4,
            // water 0.1 wide on Water (4) at 4.2 and a wall a meter wide at 5, each 4 tall, the Caster2D asking on its 3rd
            // tick. The twins, which UnityOnlyPhysics keeps Unity's, ask the same in plain C# (Casting2D). About (860, 3),
            // the twins about (900, 3)
            foreach (var (prefix, x) in new[] { ("", 860f), ("Unity", 900f) })
            {
                var caster = new GameObject(prefix + "Caster");
                caster.transform.localPosition = new Vector3(x, 3, 0);
                caster.AddComponent<BoxCollider2D>().offset = new Vector2(0, 0.3f);
                caster.AddComponent<Rigidbody2D>().bodyType = RigidbodyType2D.Kinematic;
                var knob = new GameObject(prefix + "CastKnob");
                knob.transform.SetParent(caster.transform, false);
                knob.transform.localPosition = new Vector3(2, 0.3f, 0);
                knob.AddComponent<CircleCollider2D>().radius = 0.25f;
                var made = new List<GameObject> { caster, knob };
                foreach (var (name, at, width, layer, trigger) in new[] { ("CastTrigger", 3.5f, 0.2f, 0, true), ("CastIgnored", 4f, 0.2f, 2, false),
                             ("CastWater", 4.2f, 0.1f, 4, false), ("CastWall", 5f, 1f, 0, false) })
                {
                    var wall = new GameObject(prefix + name) { layer = layer };
                    wall.transform.localPosition = new Vector3(x + at, 3, 0);
                    var shape = wall.AddComponent<BoxCollider2D>();
                    shape.size = new Vector2(width, 4);
                    shape.isTrigger = trigger;
                    made.Add(wall);
                }
                if (prefix == "")
                    caster.AddComponent<Yard2D.Caster2D>();
                else
                {
                    caster.AddComponent<Yard2D.Casting2D>();
                    foreach (var item in made) item.AddComponent<UnityOnlyPhysics>();
                }
            }
            // Colliders with no Rigidbody2D that their own code moves by their Transforms (the
            // Box2D glue's StaticAtTransform), each a box 4 wide and half a meter thick with a crate half a meter across at
            // rest on it, by its Lifter2D: Lifted a meter up, Slid a meter along x, Lowered half a meter, Tilted 10 degrees.
            // The twins, which UnityOnlyPhysics keeps Unity's, do the same in plain C# (Lifting2D). About (960, 2), the
            // twins about (1000, 2)
            foreach (var (prefix, x) in new[] { ("", 960f), ("Unity", 1000f) })
            {
                var made = new List<GameObject>();
                foreach (var (name, kind) in new[] { ("Lifted", 0), ("Slid", 1), ("Lowered", 2), ("Tilted", 3) })
                {
                    var lift = new GameObject(prefix + name + "Lift");
                    lift.transform.localPosition = new Vector3(x + 8 * kind, 2, 0);
                    lift.AddComponent<BoxCollider2D>().size = new Vector2(4, 0.5f);
                    var crate = new GameObject(prefix + name + "Crate");
                    crate.transform.localPosition = new Vector3(x + 8 * kind, 2.5f, 0);
                    crate.AddComponent<BoxCollider2D>().size = new Vector2(0.5f, 0.5f);
                    crate.AddComponent<Rigidbody2D>();
                    if (prefix == "") lift.AddComponent<Yard2D.Lifter2D>().kind = kind;
                    else lift.AddComponent<Yard2D.Lifting2D>().kind = kind;
                    made.Add(lift);
                    made.Add(crate);
                }
                if (prefix == "") continue;
                foreach (var item in made) item.AddComponent<UnityOnlyPhysics>();
            }
            // Bodies their own code freezes along an axis or takes out of the physics (Freeze
            // Position and `simulated`), each a box half a meter across in the air, by its Pauser2D: Railed with Freeze
            // Position X in the Inspector, Held frozen along y by its code, Paused with no gravity out of the physics for a
            // while, and Ghost with Simulated off in the Inspector, put in by its code. The twins, which UnityOnlyPhysics
            // keeps Unity's, do the same in plain C# (Pausing2D). About (1060, 30), the twins about (1100, 30)
            foreach (var (prefix, x) in new[] { ("", 1060f), ("Unity", 1100f) })
            {
                foreach (var (name, kind) in new[] { ("Railed", 0), ("Held", 1), ("Paused", 2), ("Ghost", 3) })
                {
                    var item = new GameObject(prefix + name);
                    item.transform.localPosition = new Vector3(x + 8 * kind, 30, 0);
                    item.AddComponent<BoxCollider2D>().size = new Vector2(0.5f, 0.5f);
                    var body = item.AddComponent<Rigidbody2D>();
                    if (kind == 0) body.constraints = RigidbodyConstraints2D.FreezePositionX;
                    if (kind == 2) body.gravityScale = 0;
                    if (kind == 3) body.simulated = false;
                    if (prefix == "") item.AddComponent<Yard2D.Pauser2D>().kind = kind;
                    else
                    {
                        item.AddComponent<Yard2D.Pausing2D>().kind = kind;
                        item.AddComponent<UnityOnlyPhysics>();
                    }
                }
            }
            // Bodies their own code sets apart from what they rest on, or makes heavier (unity-physics2d pieces 19 to 21:
            // IgnoreCollision, IgnoreLayerCollision, mass and inertia), each a box half a meter across, by its Setter2D:
            // Parted at rest on a floor of its own, Phased the same on layer 9, Weighed with no gravity and a Mass of 2, and
            // Automatic with no gravity and Use Auto Mass, its box of density 2. The twins, which UnityOnlyPhysics keeps
            // Unity's with their floors, do the same in plain C# (Setting2D). About (1140, 30), the twins about (1180, 30)
            foreach (var (prefix, x) in new[] { ("", 1140f), ("Unity", 1180f) })
            {
                foreach (var (name, kind) in new[] { ("Parted", 0), ("Phased", 1), ("Weighed", 2), ("Automatic", 3) })
                {
                    var item = new GameObject(prefix + name) { layer = kind == 1 ? 9 : 0 };
                    item.transform.localPosition = new Vector3(x + 8 * kind, 30.25f, 0);
                    var box = item.AddComponent<BoxCollider2D>();
                    box.size = new Vector2(0.5f, 0.5f);
                    var body = item.AddComponent<Rigidbody2D>();
                    if (kind == 2)
                    {
                        body.gravityScale = 0;
                        body.mass = 2;
                    }
                    if (kind == 3)
                    {
                        body.gravityScale = 0;
                        body.useAutoMass = true;
                        box.density = 2;
                    }
                    GameObject ground = null;
                    if (kind < 2)
                    {
                        // A floor 4 wide whose top is at y 30, on Default
                        ground = new GameObject(prefix + name + "Floor");
                        ground.transform.localPosition = new Vector3(x + 8 * kind, 29.75f, 0);
                        ground.AddComponent<BoxCollider2D>().size = new Vector2(4, 0.5f);
                    }
                    if (prefix == "") item.AddComponent<Yard2D.Setter2D>().kind = kind;
                    else
                    {
                        item.AddComponent<Yard2D.Setting2D>().kind = kind;
                        item.AddComponent<UnityOnlyPhysics>();
                        if (ground != null) ground.AddComponent<UnityOnlyPhysics>();
                    }
                }
            }
            // Bodies their own code makes a trigger or solid, each a box half a meter across over a floor of its own 4 wide
            // whose top is at y 30, by its Phaser2D: Sunk at rest on its floor, of the slippery material, made a trigger;
            // Landed two meters over where it would rest, a trigger, made solid; Risen, a trigger with no gravity half in
            // its floor, made solid. The twins, which UnityOnlyPhysics keeps Unity's with their floors, do the same in
            // plain C# (Phasing2D). About (1220, 30), the twins about (1260, 30)
            foreach (var (prefix, x) in new[] { ("", 1220f), ("Unity", 1260f) })
            {
                foreach (var (name, kind) in new[] { ("Sunk", 0), ("Landed", 1), ("Risen", 2) })
                {
                    var item = new GameObject(prefix + name);
                    item.transform.localPosition = new Vector3(x + 8 * kind, kind == 0 ? 30.25f : kind == 1 ? 32.25f : 30f, 0);
                    var box = item.AddComponent<BoxCollider2D>();
                    box.size = new Vector2(0.5f, 0.5f);
                    if (kind == 0) box.sharedMaterial = slippery;
                    else box.isTrigger = true;
                    item.AddComponent<Rigidbody2D>().gravityScale = kind == 2 ? 0 : 1;
                    var ground = new GameObject(prefix + name + "Floor");
                    ground.transform.localPosition = new Vector3(x + 8 * kind, 29.75f, 0);
                    ground.AddComponent<BoxCollider2D>().size = new Vector2(4, 0.5f);
                    if (prefix == "") item.AddComponent<Yard2D.Phaser2D>().kind = kind;
                    else
                    {
                        item.AddComponent<Yard2D.Phasing2D>().kind = kind;
                        item.AddComponent<UnityOnlyPhysics>();
                        ground.AddComponent<UnityOnlyPhysics>();
                    }
                }
            }
            // ContactFilter2D, by Sifter2D: a crate a meter across at rest on a floor 10 wide, with a wall a meter wide and 2
            // tall on layer 9 against its right side and water 0.4 across on Water (4) over its left, its ground filter
            // (the normal between 45 and 135) set here as in the Inspector; and 20 to its right a kinematic box a meter
            // across at y -30, under every other block's row (the Caster's cast that goes on forever meets what is at y 3),
            // with a trigger 0.2 wide 2 to its left, walls 0.2 wide on Ignore Raycast (2), 9 and Ledge (8) 3, 4 and 5 to its
            // left, each 4 tall. The twins, which UnityOnlyPhysics keeps Unity's, ask the same in plain C# (Sifting2D). About
            // (1300, 0), the twins about (1340, 0)
            foreach (var (prefix, x) in new[] { ("", 1300f), ("Unity", 1340f) })
            {
                var made = new List<GameObject>();
                GameObject piece(string name, Vector2 at, Vector2 size, int layer, bool trigger)
                {
                    var item = new GameObject(prefix + name) { layer = layer };
                    item.transform.localPosition = at;
                    var box = item.AddComponent<BoxCollider2D>();
                    box.size = size;
                    box.isTrigger = trigger;
                    made.Add(item);
                    return item;
                }
                piece("SiftFloor", new Vector2(x, -0.5f), new Vector2(10, 1), 0, false);
                piece("SiftWall", new Vector2(x + 1, 1), new Vector2(1, 2), 9, false);
                piece("SiftWater", new Vector2(x - 0.4f, 0.5f), new Vector2(0.4f, 0.4f), 4, true);
                var crate = piece("SiftCrate", new Vector2(x, 0.5f), Vector2.one, 0, false);
                crate.AddComponent<Rigidbody2D>();
                piece("SiftTrigger", new Vector2(x + 18, -30), new Vector2(0.2f, 4), 0, true);
                piece("SiftIgnored", new Vector2(x + 17, -30), new Vector2(0.2f, 4), 2, false);
                piece("SiftNine", new Vector2(x + 16, -30), new Vector2(0.2f, 4), 9, false);
                piece("SiftLedge", new Vector2(x + 15, -30), new Vector2(0.2f, 4), Ledge, false);
                var mover = piece("SiftMover", new Vector2(x + 20, -30), Vector2.one, 0, false);
                mover.AddComponent<Rigidbody2D>().bodyType = RigidbodyType2D.Kinematic;
                var ground = new ContactFilter2D();
                ground.SetNormalAngle(45, 135);
                foreach (var (item, kind) in new[] { (crate, 0), (mover, 1) })
                {
                    if (prefix == "")
                    {
                        var sifter = item.AddComponent<Yard2D.Sifter2D>();
                        sifter.kind = kind;
                        sifter.ground = ground;
                    }
                    else
                    {
                        var sifting = item.AddComponent<Yard2D.Sifting2D>();
                        sifting.kind = kind;
                        sifting.ground = ground;
                    }
                }
                if (prefix != "")
                    foreach (var item in made) item.AddComponent<UnityOnlyPhysics>();
            }
            // A collider given another material by its own code, by Skater2D: a box half a meter across at rest on a floor of
            // its own 12 wide, both of Unity's default material, given on its 5th tick the slippery material the Inspector set
            // in its `ice` (SkaterIce) or one its code makes with a friction of 1 (SkaterRubber), and pushed along at 4 meters a
            // second. A body whose own code moves its collider's offset, by Croucher2D: a box a meter across with no gravity,
            // pushed right toward a bar a meter across whose bottom is 0.3 under its top, which crouches, its collider 0.6
            // down, and goes under (Croucher) or stands and stops there (Stander). The twins, which UnityOnlyPhysics keeps
            // Unity's with their floors and bars, do the same in plain C# (Skating2D, Crouching2D). About (1380, 0), the twins
            // about (1420, 0)
            foreach (var (prefix, x) in new[] { ("", 1380f), ("Unity", 1420f) })
            {
                var made = new List<GameObject>();
                foreach (var (name, kind) in new[] { ("SkaterIce", 0), ("SkaterRubber", 1) })
                {
                    var item = new GameObject(prefix + name);
                    item.transform.localPosition = new Vector3(x, 0.25f + 10 * kind, 0);
                    item.AddComponent<BoxCollider2D>().size = new Vector2(0.5f, 0.5f);
                    item.AddComponent<Rigidbody2D>();
                    var ground = new GameObject(prefix + name + "Floor");
                    ground.transform.localPosition = new Vector3(x + 4, -0.25f + 10 * kind, 0);
                    ground.AddComponent<BoxCollider2D>().size = new Vector2(12, 0.5f);
                    made.Add(ground);
                    if (prefix == "")
                    {
                        var skater = item.AddComponent<Yard2D.Skater2D>();
                        skater.kind = kind;
                        skater.ice = slippery;
                    }
                    else
                    {
                        var skating = item.AddComponent<Yard2D.Skating2D>();
                        skating.kind = kind;
                        skating.ice = slippery;
                        made.Add(item);
                    }
                }
                foreach (var (name, kind) in new[] { ("Croucher", 0), ("Stander", 1) })
                {
                    var item = new GameObject(prefix + name);
                    item.transform.localPosition = new Vector3(x, 21 + 10 * kind, 0);
                    item.AddComponent<BoxCollider2D>();
                    // Kept from turning: the bar meets its top, which would tip it over, as two solvers tip it apart
                    var body = item.AddComponent<Rigidbody2D>();
                    body.gravityScale = 0;
                    body.constraints = RigidbodyConstraints2D.FreezeRotation;
                    var bar = new GameObject(prefix + name + "Bar");
                    bar.transform.localPosition = new Vector3(x + 5, 21.7f + 10 * kind, 0);
                    bar.AddComponent<BoxCollider2D>();
                    made.Add(bar);
                    if (prefix == "") item.AddComponent<Yard2D.Croucher2D>().kind = kind;
                    else
                    {
                        item.AddComponent<Yard2D.Crouching2D>().kind = kind;
                        made.Add(item);
                    }
                }
                if (prefix != "")
                    foreach (var item in made) item.AddComponent<UnityOnlyPhysics>();
            }
            Simulated(scene);
            GameObject.Find("Tugger").GetComponent<Yard2D.Tugger2D>().target = GameObject.Find("Tugged").GetComponent<PurrNet.Cheetah.PurrRigidbody2D>();
            EditorSceneManager.SaveScene(scene, ScenePath);
            // The build's only scene, which the match starts in
            EditorBuildSettings.scenes = new[] { new EditorBuildSettingsScene(ScenePath, true) };
            AssetDatabase.SaveAssets();
            Debug.Log($"[setup] Fixed Timestep {Time.fixedDeltaTime}, gravity {Physics2D.gravity}, bounce threshold {Physics2D.bounceThreshold}, " +
                      $"layer {LayerMask.LayerToName(Ledge)} {(Physics2D.GetIgnoreLayerCollision(0, Ledge) ? "passes" : "meets")} Default");
            // The Hits2D scene, whose scripts on child colliders' objects hear what Unity's own do (HitsSetup2D.cs)
            HitsSetup2D.Make();
            // The Speeds2D scene, whose objects come at a crate each way one moves (SpeedsSetup2D.cs)
            SpeedsSetup2D.Make();
            // The Stays2D scene, whose scripts hear the Stays Unity's own beside them hear (StaysSetup2D.cs)
            StaysSetup2D.Make();
            // The Turned2D scene, a one-way platform turned under a crate asleep on it (TurnedSetup2D.cs)
            TurnedSetup2D.Make();
            // The Bodies2D scene, whose bodies are the package's PurrRigidbody2D and its joints the package's (Bodies2DSetup.cs)
            Bodies2DSetup.Make();
            // The Tilemap2D scene, whose levels are Tilemaps with a TilemapCollider2D (TilemapSetup2D.cs)
            TilemapSetup2D.Make();
            // The Walls2D scene, whose levels of tiles are prefabs, placed in it and spawned by code (WallsSetup2D.cs)
            WallsSetup2D.Make();
            // ...and bodies of merged colliders, beside Unity's own (Tests/Play/Blocks2DTests.cs)
            BlocksSetup2D.Make();
            // The Switches2D scene, whose colliders another object's code changes (SwitchesSetup2D.cs)
            SwitchesSetup2D.Make();
            // The Pieces2D scene, whose boxes slide along and rest on colliders of several shapes (PiecesSetup2D.cs)
            PiecesSetup2D.Make();
            // The ActiveParts2D scene, children of a body turned off and on by code (ActivePartsSetup2D.cs)
            ActivePartsSetup2D.Make();
            // The Decks2D scene, what code sets of platforms, materials and what a body weighs (DecksSetup2D.cs)
            DecksSetup2D.Make();
            // The Sizes2D scene, whose code sets its colliders' own sizes (SizesSetup2D.cs)
            SizesSetup2D.Make();
            // The Swings2D scene, whose colliders are on the bones of what a PurrAnimator plays (SwingsSetup2D.cs)
            SwingsSetup2D.Make();
            // The Looks2D scene, whose clips change sprites, colours and a script's fields (LooksSetup2D.cs)
            LooksSetup2D.Make();
            // The Loops2D scene, whose characters run around loops, up slopes and into walls (LoopsSetup2D.cs)
            LoopsSetup2D.Make();
            // The Hitboxes2D scene, whose clips turn 2D colliders on, size them and make them triggers (HitboxesSetup2D.cs)
            HitboxesSetup2D.Make();
        }
    }
}
