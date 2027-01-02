using System.IO;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using PurrRigidbody = PurrNet.Cheetah.PurrRigidbody;

namespace Yard.Editor
{
    // How the physics project's scene, its prefab and its two settings were made, through Unity's own API:
    // Unity's own Rigidbody and colliders, which purr bakes into the simulation's
    // physics, on objects with no script of the game's. Run again in a batch editor and commit what it writes:
    //   node unity/tests/run.mjs --project unity/Physics --setup --editor <Unity executable> --purr <purr> --work <folder>
    public static class Setup
    {
        const string RockPath = "Assets/Prefabs/Rock.prefab";
        const string ScenePath = "Assets/Scenes/Physics.unity";
        const string HillPath = "Assets/Terrains/Hill.asset";
        const int Ghost = 8;

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Prefabs");
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();

            // What the match reads of the project's settings: a tick every 0.025 seconds, 40 a second, and a gravity of
            // 12 down, neither of them Unity's default (0.02 and 9.81) nor the Box3D package's (10), so a test that
            // sees them sees what purr read
            Time.fixedDeltaTime = 0.025f;
            Physics.gravity = new Vector3(0, -12, 0);
            // A layer of the project's, Ghost, 8, whose colliders and Default's pass each other by (the Layer Collision
            // Matrix), which purr bakes into every collider's filter and declares for the game's code
            var tags = new SerializedObject(AssetDatabase.LoadAllAssetsAtPath("ProjectSettings/TagManager.asset")[0]);
            tags.FindProperty("layers").GetArrayElementAtIndex(Ghost).stringValue = "Ghost";
            // Two tags of the project's, Metal, which the Magnet keeps the bodies of, and Iron, its twin's
            var tagNames = tags.FindProperty("tags");
            foreach (var name in new[] { "Metal", "Iron" })
            {
                var known = false;
                for (var i = 0; i < tagNames.arraySize; i++) known |= tagNames.GetArrayElementAtIndex(i).stringValue == name;
                if (known) continue;
                tagNames.InsertArrayElementAtIndex(tagNames.arraySize);
                tagNames.GetArrayElementAtIndex(tagNames.arraySize - 1).stringValue = name;
            }
            tags.ApplyModifiedPropertiesWithoutUndo();
            Physics.IgnoreLayerCollision(0, Ghost);
            foreach (var path in new[] { "ProjectSettings/TimeManager.asset", "ProjectSettings/DynamicsManager.asset", "ProjectSettings/TagManager.asset" })
            {
                foreach (var setting in AssetDatabase.LoadAllAssetsAtPath(path)) EditorUtility.SetDirty(setting);
            }

            // What a dropper drops: a Rigidbody and a sphere half a meter across, and nothing of the game's
            var rock = new GameObject("Rock");
            rock.transform.localPosition = new Vector3(100, 100, 100); // Far from where one is ever made
            rock.AddComponent<SphereCollider>().radius = 0.25f;
            rock.AddComponent<Rigidbody>().mass = 2;
            PurrBodies.MakeSimulated(rock);
            PrefabUtility.SaveAsPrefabAsset(rock, RockPath);
            Object.DestroyImmediate(rock);

            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            // A floor whose top is at y = 0: a BoxCollider scaled 20 wide and deep, and no Rigidbody, so scenery
            var floor = new GameObject("Floor");
            floor.transform.localPosition = new Vector3(0, -0.5f, 0);
            floor.transform.localScale = new Vector3(20, 1, 20);
            floor.AddComponent<BoxCollider>();
            // A ball a meter across, 10 meters up: it falls for over a second, and rests with its center half a meter
            // above the floor
            var ball = new GameObject("Ball");
            ball.transform.localPosition = new Vector3(0, 10, 0);
            ball.AddComponent<SphereCollider>();
            ball.AddComponent<Rigidbody>();
            // ...with a plain script whose OnCollisionEnter Unity never sends it (Clink), which the runner says; and a
            // plain script elsewhere that reads its Rigidbody each frame (Gauge: plain C# sees the simulation's body)
            ball.AddComponent<Clink>();
            new GameObject("Gauge").AddComponent<Gauge>(); // (its `watched` is the ball's body: Simulated, below)
            // A crate that's Unity's own (UnityOnlyPhysics), 2 meters up: no entity, its Rigidbody left to Unity's own
            // physics, which it falls by onto the floor's collider
            var crate = new GameObject("Crate");
            crate.transform.localPosition = new Vector3(5, 2, 5);
            crate.AddComponent<BoxCollider>();
            crate.AddComponent<Rigidbody>();
            crate.AddComponent<UnityOnlyPhysics>();
            // ...whose OnCollisionEnter, Unity's own, says what PhysX hands it as it lands (Landing, plain C#)
            crate.AddComponent<Landing>();
            // A coin the ball falls through, 5 meters up: a trigger a meter wide with no Rigidbody (scenery, a sensor
            // in the simulation), beside the Looker's ray (x 0.25 to 1.25, the ball's x -0.5 to 0.5), whose marked
            // OnTriggerEnter the simulation sends (Coin)
            var coin = new GameObject("Coin");
            coin.transform.localPosition = new Vector3(0.75f, 5, 0);
            coin.AddComponent<BoxCollider>().isTrigger = true;
            coin.AddComponent<Coin>();
            // A statue with a MeshCollider that has no mesh, which has nothing to collide with: purr says so of it, by its
            // name, and leaves it out of the simulation
            var statue = new GameObject("Statue");
            statue.transform.localPosition = new Vector3(8, 0, 8);
            statue.AddComponent<MeshCollider>();
            // Meshes, 30 meters along x where nothing else is: a floor of Unity's Plane, 10
            // meters square with its top 10 meters up, and on it a ramp of Unity's Cube, 6 meters long and rising 15
            // degrees toward +z, each a MeshCollider with no Rigidbody, which the editor exports and the simulation has
            // as static meshes; a ball dropped onto the floor beside the ramp, and one onto the ramp's high end, which
            // rolls down it. Beside them, 15 meters along z, the same of Unity's own, which UnityOnlyPhysics keeps Unity's
            var plane = PrimitiveMesh(PrimitiveType.Plane);
            var cube = PrimitiveMesh(PrimitiveType.Cube);
            foreach (var (suffix, z) in new[] { ("", 0f), ("Unity", 15f) })
            {
                var meshFloor = new GameObject("MeshFloor" + suffix);
                meshFloor.transform.localPosition = new Vector3(30, 10, z);
                meshFloor.AddComponent<MeshCollider>().sharedMesh = plane;
                var meshRamp = new GameObject("MeshRamp" + suffix);
                meshRamp.transform.localPosition = new Vector3(32, 11, z + 1);
                meshRamp.transform.localRotation = Quaternion.Euler(-15, 0, 0);
                meshRamp.transform.localScale = new Vector3(3, 0.2f, 6);
                meshRamp.AddComponent<MeshCollider>().sharedMesh = cube;
                if (suffix == "Unity")
                {
                    meshFloor.AddComponent<UnityOnlyPhysics>();
                    meshRamp.AddComponent<UnityOnlyPhysics>();
                }
                Rigged("MeshBall" + suffix, new Vector3(28, 12, z - 2), suffix).AddComponent<SphereCollider>();
                Rigged("MeshRoller" + suffix, new Vector3(32, 12.4f, z + 3), suffix).AddComponent<SphereCollider>();
                // A crate whose collider is a Convex MeshCollider of Unity's Cube, 1 by 0.5 by 2 meters and turned 45
                // degrees about y, dropped onto the floor beside the ramp: a hull on its falling body
                var meshCrate = Rigged("MeshCrate" + suffix, new Vector3(27, 13, z + 3), suffix);
                meshCrate.transform.localRotation = Quaternion.Euler(0, 45, 0);
                meshCrate.transform.localScale = new Vector3(1, 0.5f, 2);
                var hull = meshCrate.AddComponent<MeshCollider>();
                hull.convex = true;
                hull.sharedMesh = cube;
            }
            // A terrain, 60 meters along x where nothing else is: 32 meters square, its
            // heights 33 by 33 a meter apart, a slope from 4 meters high at its -x edge down to its middle (14 degrees)
            // and flat after it, with a hole 4 meters square in the flat. A Terrain and its TerrainCollider with no
            // Rigidbody, which the editor exports and the simulation has as a height field; on it a ball that rolls down
            // the slope, one dropped onto the flat, and one dropped over the hole, which falls through it. Beside it, 40
            // meters along z, a terrain of the same TerrainData and balls that UnityOnlyPhysics keeps Unity's own
            Directory.CreateDirectory("Assets/Terrains");
            var hill = new TerrainData { heightmapResolution = 33 };
            hill.size = new Vector3(32, 8, 32);
            var heights = new float[33, 33]; // [z, x], each of the 8 meters
            for (var z = 0; z < 33; z++)
            {
                for (var x = 0; x < 33; x++) heights[z, x] = x < 16 ? (16 - x) / 32f : 0;
            }
            hill.SetHeights(0, 0, heights);
            hill.SetHoles(24, 6, new bool[4, 4]); // Cells x 24 to 27 and z 6 to 9: false, a hole
            AssetDatabase.CreateAsset(hill, HillPath);
            foreach (var (suffix, z) in new[] { ("", 0f), ("Unity", 40f) })
            {
                var ground = Terrain.CreateTerrainGameObject(hill);
                ground.name = "Hill" + suffix;
                ground.transform.localPosition = new Vector3(60, 0, z);
                if (suffix == "Unity") ground.AddComponent<UnityOnlyPhysics>();
                Rigged("HillRoller" + suffix, new Vector3(62, 4.2f, z + 16), suffix).AddComponent<SphereCollider>();
                Rigged("HillBall" + suffix, new Vector3(80, 2, z + 24), suffix).AddComponent<SphereCollider>();
                Rigged("HillFaller" + suffix, new Vector3(86, 3, z + 8), suffix).AddComponent<SphereCollider>();
            }
            // A ball of 2 kilograms that floats, 3 meters up (its Rigidbody uses no gravity), which the game's own code
            // pushes when a test tells it to (Kicker: its Rigidbody in simulated code)
            var kicked = new GameObject("Kicked");
            kicked.transform.localPosition = new Vector3(-5, 3, 5);
            kicked.AddComponent<SphereCollider>();
            var floating = kicked.AddComponent<Rigidbody>();
            floating.mass = 2;
            floating.useGravity = false;
            kicked.AddComponent<Kicker>();
            // Another floating ball of 2 kilograms, with no script, and what pulls it through a Rigidbody the Inspector
            // gave it, the ball's (Tugger: another object's Rigidbody in simulated code, a reference to its entity)
            var tugged = new GameObject("Tugged");
            tugged.transform.localPosition = new Vector3(-6, 3, 1);
            tugged.AddComponent<SphereCollider>();
            var pulled = tugged.AddComponent<Rigidbody>();
            pulled.mass = 2;
            pulled.useGravity = false;
            var tugger = new GameObject("Tugger");
            tugger.transform.localPosition = new Vector3(-6, 0, 1);
            tugger.AddComponent<Tugger>(); // (its `target` is the Tugged ball's body: Simulated, below)
            // What drops rocks, when the tests tell it to
            var dropper = new GameObject("Dropper");
            dropper.transform.localPosition = new Vector3(-5, 0, -5);
            dropper.AddComponent<Dropper>();
            // What looks down over the ball with Unity's Physics in simulated code, 15 meters up, with no collider of
            // its own (Looker: the simulation's physics answers)
            var looker = new GameObject("Looker");
            looker.transform.localPosition = new Vector3(0, 15, 0);
            looker.AddComponent<Looker>();
            // An L of two boxes on one object, a Rigidbody of 2 kilograms: a leg 2 meters long and a foot 1.5 long beside
            // its bottom along its x, dropped from 2 meters turned 80 degrees about z, so it lands on the leg's end and
            // lies down on its leg, the foot up and off the floor. Beside it the same L that UnityOnlyPhysics keeps
            // Unity's own
            foreach (var (name, z) in new[] { ("L", -6f), ("UnityL", -2f) })
            {
                var l = new GameObject(name);
                l.transform.localPosition = new Vector3(8, 2, z);
                l.transform.localRotation = Quaternion.Euler(0, 0, 80);
                var foot = l.AddComponent<BoxCollider>();
                foot.size = new Vector3(1.5f, 0.5f, 0.5f);
                foot.center = new Vector3(1, -0.75f, 0);
                l.AddComponent<BoxCollider>().size = new Vector3(0.5f, 2, 0.5f);
                l.AddComponent<Rigidbody>().mass = 2;
                if (name == "UnityL") l.AddComponent<UnityOnlyPhysics>();
            }
            // A ramp 6 meters long rising 15 degrees toward +z, a capsule along X on it (a Rigidbody, its CapsuleCollider's
            // Direction X-Axis), which rolls down it toward -z, and a curb on the floor that stops it
            var ramp = new GameObject("Ramp");
            ramp.transform.localPosition = new Vector3(-8.5f, 1, 6);
            ramp.transform.localRotation = Quaternion.Euler(-15, 0, 0);
            ramp.transform.localScale = new Vector3(3, 0.2f, 6);
            ramp.AddComponent<BoxCollider>();
            var roller = new GameObject("Roller");
            roller.transform.localPosition = new Vector3(-8.5f, 1.9f, 7.5f);
            var pin = roller.AddComponent<CapsuleCollider>();
            pin.direction = 0;
            pin.radius = 0.25f;
            pin.height = 1.5f;
            roller.AddComponent<Rigidbody>();
            var curb = new GameObject("Curb");
            curb.transform.localPosition = new Vector3(-8.5f, 0.25f, 0);
            curb.AddComponent<BoxCollider>().size = new Vector3(3, 0.5f, 0.2f);
            // Scenery of two BoxColliders on one object, the second 3 meters along x, which purr makes an entity of its
            // own under the object's; the game's Pair looks down onto the second, and finds the object's own Pair there
            var pair = new GameObject("Pair");
            pair.transform.localPosition = new Vector3(5, 0.5f, 9);
            pair.AddComponent<BoxCollider>();
            pair.AddComponent<BoxCollider>().center = new Vector3(3, 0, 0);
            pair.AddComponent<Pair>();
            // Scenery of two BoxColliders on one object on Default, the second 2 meters back along x, which its code puts
            // on Ghost (Phaser: a layer set from simulated code)
            var phaser = new GameObject("Phaser");
            phaser.transform.localPosition = new Vector3(0, 0.5f, 9);
            phaser.AddComponent<BoxCollider>();
            phaser.AddComponent<BoxCollider>().center = new Vector3(-2, 0, 0);
            phaser.AddComponent<Phaser>();
            // A trapdoor, scenery of a box a meter across whose top is 2.5 meters up, with a crate half a meter across
            // resting on it, which its code turns off (Trapdoor: a collider turned off from simulated code); and beside it
            // a hatch the same, its box off in the Inspector, with a ball half a meter across dropped from 6 meters over
            // it, which its code turns on before the ball gets there (Hatch)
            var trapdoor = new GameObject("Trapdoor");
            trapdoor.transform.localPosition = new Vector3(1, 2, 6.5f);
            trapdoor.AddComponent<BoxCollider>();
            trapdoor.AddComponent<Trapdoor>();
            var trapCrate = new GameObject("TrapCrate");
            trapCrate.transform.localPosition = new Vector3(1, 2.75f, 6.5f);
            trapCrate.AddComponent<BoxCollider>().size = new Vector3(0.5f, 0.5f, 0.5f);
            trapCrate.AddComponent<Rigidbody>();
            var hatch = new GameObject("Hatch");
            hatch.transform.localPosition = new Vector3(3, 2, 6.5f);
            hatch.AddComponent<BoxCollider>().enabled = false;
            hatch.AddComponent<Hatch>();
            var hatchBall = new GameObject("HatchBall");
            hatchBall.transform.localPosition = new Vector3(3, 6, 6.5f);
            hatchBall.AddComponent<SphereCollider>().radius = 0.25f;
            hatchBall.AddComponent<Rigidbody>();
            // A lift, a kinematic box 2 meters across and 0.2 high, with a crate half a meter across resting on it, which
            // its code sends a meter up and turns a quarter about y (Lift: Rigidbody.MovePosition and MoveRotation from
            // simulated code)
            var lift = new GameObject("Lift");
            lift.transform.localPosition = new Vector3(3, 0.5f, -7);
            lift.AddComponent<BoxCollider>().size = new Vector3(2, 0.2f, 2);
            lift.AddComponent<Rigidbody>().isKinematic = true;
            lift.AddComponent<Lift>();
            var liftCrate = new GameObject("LiftCrate");
            liftCrate.transform.localPosition = new Vector3(3, 0.85f, -7);
            liftCrate.AddComponent<BoxCollider>().size = new Vector3(0.5f, 0.5f, 0.5f);
            liftCrate.AddComponent<Rigidbody>();
            // A blast, 20 meters up and off the floor's side, where nothing else is, and beside it, 12 meters along z, the
            // same blast of Unity's own (UnityBlaster) on twins that UnityOnlyPhysics keeps Unity's: each blows two crates
            // that don't fall and don't slow, a cube of a kilogram 3 meters along -x and 1.5 down from it and one of 2
            // kilograms turned (20, 30, 10), half a meter along x, 2 down and 3 along z (Blaster: AddExplosionForce from
            // an overlap in simulated code)
            var ownCrates = new Rigidbody[2];
            foreach (var (suffix, z) in new[] { ("", 0f), ("Unity", 12f) })
            {
                var blaster = new GameObject("Blaster" + suffix);
                blaster.transform.localPosition = new Vector3(-20, 20, z);
                for (var i = 0; i < 2; i++)
                {
                    var blown = Rigged("BlastCrate" + (i + 1) + suffix, blaster.transform.localPosition + (i == 0 ? new Vector3(-3, -1.5f, 0) : new Vector3(0.5f, -2, 3)), suffix);
                    if (i == 1) blown.transform.localRotation = Quaternion.Euler(20, 30, 10);
                    blown.AddComponent<BoxCollider>();
                    var blownBody = blown.GetComponent<Rigidbody>();
                    blownBody.mass = i + 1;
                    blownBody.useGravity = false;
                    blownBody.angularDamping = 0;
                    if (suffix == "Unity") ownCrates[i] = blownBody;
                }
                if (suffix == "") blaster.AddComponent<Blaster>();
                else blaster.AddComponent<UnityBlaster>().crates = ownCrates;
            }
            // A magnet 40 meters off along -x and 30 up, where nothing else is, and beside it, 12 meters along z, the same
            // magnet of Unity's own (UnityMagnet) on twins that UnityOnlyPhysics keeps Unity's: each pulls a crate of a
            // kilogram 3 meters along x, tagged Metal (Iron for the twin), and leaves alone an untagged one 3 meters up,
            // neither of which falls (Magnet: a List<Rigidbody> filled from FindObjectsOfType<Rigidbody>() in simulated code)
            foreach (var (suffix, z) in new[] { ("", 0f), ("Unity", 12f) })
            {
                var magnet = new GameObject("Magnet" + suffix);
                magnet.transform.localPosition = new Vector3(-40, 30, z);
                foreach (var (name, at, tag) in new[] { ("MagnetCrate", new Vector3(3, 0, 0), suffix == "" ? "Metal" : "Iron"), ("MagnetPlain", new Vector3(0, 3, 0), "Untagged") })
                {
                    var attracted = Rigged(name + suffix, magnet.transform.localPosition + at, suffix);
                    attracted.tag = tag;
                    attracted.AddComponent<BoxCollider>();
                    attracted.GetComponent<Rigidbody>().useGravity = false;
                }
                if (suffix == "") magnet.AddComponent<Magnet>();
                else magnet.AddComponent<UnityMagnet>();
            }
            // An updraft 40 meters off along -x and 12 back, a trigger box 4 meters across from 8 to 12 meters up, with a
            // crate 2 meters across over it at 16.56 that falls through it, and beside it, 12 meters further back, the
            // same of Unity's own (UnityUpdraft) that UnityOnlyPhysics keeps Unity's. The crate comes in as the step of
            // the updraft's 31st tick ends and leaves as its 53rd's does, 7 centimeters or more from an edge at every
            // tick, the same in PhysX's one step a tick and Box3D's four, so that how long the two hold it can't differ
            // by a tick (Updraft: a List<PurrRigidbody> filled by OnTriggerEnter in simulated code; PhysX says each a
            // step later, from where a step began). It's 2 meters across so that
            // it never moves half its least extent in a step (Box3D's, from its middle to a face: 0.32 m a tick at the
            // most, against 0.5): Box3D sweeps a body that does, and a swept body stays in a sensor a tick or two after
            // it has left it, where Unity's trigger lets go as it leaves (unity/dev.purrnet.cheetah/Documentation~/physics.md, "Where it behaves
            // differently from Unity")
            foreach (var (suffix, z) in new[] { ("", -12f), ("Unity", -24f) })
            {
                var updraft = new GameObject("Updraft" + suffix);
                updraft.transform.localPosition = new Vector3(-40, 10, z);
                var draft = updraft.AddComponent<BoxCollider>();
                draft.size = new Vector3(4, 4, 4);
                draft.isTrigger = true;
                if (suffix == "") updraft.AddComponent<Updraft>();
                else
                {
                    updraft.AddComponent<UnityOnlyPhysics>();
                    updraft.AddComponent<UnityUpdraft>();
                }
                Rigged("UpdraftCrate" + suffix, new Vector3(-40, 16.56f, z), suffix).AddComponent<BoxCollider>().size = new Vector3(2, 2, 2);
            }
            // A unit of the corpus's separation 60 meters off along -x and 30 up, where nothing else is, a meter short of a
            // post along x, each a sphere half a meter round with no Rigidbody, and beside them, 12 meters along z, the same
            // of Unity's own (UnitySeparation) that UnityOnlyPhysics keeps Unity's. The unit's overlap finds itself and the
            // post, and pushes it off along -x till they're nearly 1.2 meters apart, the overlap's radius (Separation:
            // Physics.OverlapSphereNonAlloc into an array the class keeps, in simulated code). A unit alone is pushed by
            // one script, so no order of two scripts' FixedUpdates, which Unity doesn't say, comes into what it does
            foreach (var (suffix, z) in new[] { ("", 0f), ("Unity", 12f) })
            {
                var post = new GameObject("SeparationPost" + suffix);
                post.transform.localPosition = new Vector3(-59, 30, z);
                post.AddComponent<SphereCollider>();
                var unit = new GameObject("SeparationUnit" + suffix);
                unit.transform.localPosition = new Vector3(-60, 30, z);
                unit.AddComponent<SphereCollider>();
                if (suffix == "") unit.AddComponent<Separation>().unitLayer = ~0;
                else
                {
                    post.AddComponent<UnityOnlyPhysics>();
                    unit.AddComponent<UnityOnlyPhysics>();
                    unit.AddComponent<UnitySeparation>().unitLayer = ~0;
                }
            }
            // A ghost ball on the layer Ghost, 4 meters up, which falls through the floor (Default) onto a ghost floor
            // under it (Ghost: a layer meets itself), whose top is 3 meters below the floor's; and over them the Spotter,
            // on Ghost too, whose LayerMask is Ghost alone (Spotter: layers in simulated code)
            var ghost = new GameObject("Ghost") { layer = Ghost };
            ghost.transform.localPosition = new Vector3(3, 4, -3);
            ghost.AddComponent<SphereCollider>();
            ghost.AddComponent<Rigidbody>();
            var ghostFloor = new GameObject("GhostFloor") { layer = Ghost };
            ghostFloor.transform.localPosition = new Vector3(3, -3.5f, -3);
            ghostFloor.transform.localScale = new Vector3(4, 1, 4);
            ghostFloor.AddComponent<BoxCollider>();
            var spotter = new GameObject("Spotter") { layer = Ghost };
            spotter.transform.localPosition = new Vector3(3, 15, -3);
            spotter.AddComponent<Spotter>().ghosts = 1 << Ghost;
            // Joints: each rig as the simulation has it, 9 meters back, and beside it, 1.5
            // meters nearer, the same rig that UnityOnlyPhysics keeps Unity's own, which the tests hold it to. High up,
            // where nothing else is
            foreach (var (suffix, z) in new[] { ("", -9f), ("Unity", -7.5f) })
            {
                // A pendulum: a ball of a kilogram on a hinge about z, 1.5 meters along x and 1.5 down from its pivot,
                // to the world, so it swings from 45 degrees
                var pendulum = Rigged("Pendulum" + suffix, new Vector3(-6.5f, 7.5f, z), suffix);
                pendulum.AddComponent<SphereCollider>().radius = 0.25f;
                var swing = pendulum.AddComponent<HingeJoint>();
                swing.anchor = new Vector3(-1.5f, 1.5f, 0);
                swing.axis = new Vector3(0, 0, 1);
                // A wheel turned about z by a hinge's motor at 180 degrees a second, about its middle, to the world
                var wheel = Rigged("Wheel" + suffix, new Vector3(-4, 8, z), suffix);
                wheel.AddComponent<BoxCollider>().size = new Vector3(1, 1, 0.2f);
                var motor = wheel.AddComponent<HingeJoint>();
                motor.axis = new Vector3(0, 0, 1);
                motor.useMotor = true;
                motor.motor = new JointMotor { targetVelocity = 180, force = 100 };
                // A bar 2 meters long along x, hinged about z at its left end to the world, between -20 and 45 degrees,
                // which gravity turns down to one of the two
                var bar = Rigged("Bar" + suffix, new Vector3(-1, 8, z), suffix);
                bar.AddComponent<BoxCollider>().size = new Vector3(2, 0.2f, 0.2f);
                var limited = bar.AddComponent<HingeJoint>();
                limited.anchor = new Vector3(-1, 0, 0);
                limited.axis = new Vector3(0, 0, 1);
                limited.useLimits = true;
                limited.limits = new JointLimits { min = -20, max = 45 };
                // The same bar held level by a hinge's spring (100 a radian, a damper of 5), which gravity turns down
                // until the spring holds it
                var sprung = Rigged("SprungBar" + suffix, new Vector3(2, 8, z), suffix);
                sprung.AddComponent<BoxCollider>().size = new Vector3(2, 0.2f, 0.2f);
                var hinge = sprung.AddComponent<HingeJoint>();
                hinge.anchor = new Vector3(-1, 0, 0);
                hinge.axis = new Vector3(0, 0, 1);
                hinge.useSpring = true;
                hinge.spring = new JointSpring { spring = 100, damper = 5 };
                // A box of 2 kilograms hung from the world by a spring at its top (200 a meter, a damper of 5), which
                // stretches by its weight, 24 newtons, 0.12 meters, and the joint's Tolerance, 0.025
                var hung = Rigged("Hung" + suffix, new Vector3(5, 8, z), suffix);
                hung.AddComponent<BoxCollider>().size = new Vector3(0.5f, 0.5f, 0.5f);
                hung.GetComponent<Rigidbody>().mass = 2;
                var spring = hung.AddComponent<SpringJoint>();
                spring.anchor = new Vector3(0, 0.25f, 0);
                spring.spring = 200;
                spring.damper = 5;
                // A limb: a capsule laid along x, its twist axis, at its left end to the world by a CharacterJoint whose
                // swing is 30 degrees either way, which gravity swings down to 30 degrees
                var limb = Rigged("Limb" + suffix, new Vector3(8, 8, z), suffix);
                var bone = limb.AddComponent<CapsuleCollider>();
                bone.direction = 0;
                bone.radius = 0.15f;
                bone.height = 1.5f;
                var shoulder = limb.AddComponent<CharacterJoint>();
                shoulder.anchor = new Vector3(-0.75f, 0, 0);
                shoulder.axis = new Vector3(1, 0, 0);
                shoulder.swingAxis = new Vector3(0, 1, 0);
                shoulder.swing1Limit = new SoftJointLimit { limit = 30 };
                shoulder.swing2Limit = new SoftJointLimit { limit = 30 };
                // Two boxes of a meter half a meter apart, the second welded to the first (FixedJoint), which fall onto
                // the floor as one
                var first = Rigged("Welded" + suffix, new Vector3(-6, 3, z), suffix);
                first.AddComponent<BoxCollider>();
                var second = Rigged("WeldedTo" + suffix, new Vector3(-4.5f, 3, z), suffix);
                second.AddComponent<BoxCollider>();
                second.AddComponent<FixedJoint>().connectedBody = first.GetComponent<Rigidbody>();
                // A box held by a ConfigurableJoint to the world that lets it slide along its y alone, a meter either
                // way: it falls a meter
                var slider = Rigged("Slider" + suffix, new Vector3(-2, 8, z - 3), suffix);
                slider.AddComponent<BoxCollider>().size = new Vector3(0.5f, 0.5f, 0.5f);
                var slide = slider.AddComponent<ConfigurableJoint>();
                slide.axis = new Vector3(0, 1, 0);
                slide.xMotion = ConfigurableJointMotion.Limited;
                slide.yMotion = slide.zMotion = ConfigurableJointMotion.Locked;
                slide.angularXMotion = slide.angularYMotion = slide.angularZMotion = ConfigurableJointMotion.Locked;
                slide.linearLimit = new SoftJointLimit { limit = 1 };
                // A box welded to the world (FixedJoint, no connected body), which stays where it is
                var held = Rigged("Held" + suffix, new Vector3(1, 8, z - 3), suffix);
                held.AddComponent<BoxCollider>().size = new Vector3(0.5f, 0.5f, 0.5f);
                held.AddComponent<FixedJoint>();
                // A ConfigurableJoint's drives, each to the world at its object's middle,
                // where gravity doesn't turn it: a stick a meter tall hinged about x, its Angular X Drive (50 a radian, a
                // damper of 5) toward a Target Rotation of 30 degrees about x; a box that slides along x, its X Drive (50
                // a meter, a damper of 10) toward a Target Position of half a meter; a stick on a ball joint in Slerp
                // mode toward 20 degrees about x then 25 about z; and a stick hinged about z (the joint's x) whose drive
                // and target of 45 degrees the game's code sets (Raiser), Unity's twin's set here
                var drive = new JointDrive { positionSpring = 50, positionDamper = 5, maximumForce = float.MaxValue };
                var drivenHinge = Driven("DrivenHinge" + suffix, new Vector3(4, 8, z - 3), suffix, Vector3.right, false, false);
                drivenHinge.angularXDrive = drive;
                drivenHinge.targetRotation = Quaternion.Euler(30, 0, 0);
                var drivenSlider = Driven("DrivenSlider" + suffix, new Vector3(7, 8, z - 3), suffix, Vector3.right, true, false);
                drivenSlider.xDrive = new JointDrive { positionSpring = 50, positionDamper = 10, maximumForce = float.MaxValue };
                drivenSlider.targetPosition = new Vector3(0.5f, 0, 0);
                var drivenBall = Driven("DrivenBall" + suffix, new Vector3(10, 8, z - 3), suffix, Vector3.right, false, true);
                drivenBall.rotationDriveMode = RotationDriveMode.Slerp;
                drivenBall.slerpDrive = drive;
                drivenBall.targetRotation = Quaternion.Euler(20, 0, 0) * Quaternion.Euler(0, 0, 25);
                var raised = Driven("Raised" + suffix, new Vector3(13, 8, z - 3), suffix, Vector3.forward, false, false);
                if (suffix == "Unity")
                {
                    raised.angularXDrive = drive;
                    raised.targetRotation = Quaternion.Euler(45, 0, 0);
                }
                else raised.gameObject.AddComponent<Raiser>();
            }
            Simulated(scene);
            GameObject.Find("Gauge").GetComponent<Gauge>().watched = GameObject.Find("Ball").GetComponent<PurrRigidbody>();
            GameObject.Find("Tugger").GetComponent<Tugger>().target = GameObject.Find("Tugged").GetComponent<PurrRigidbody>();
            EditorSceneManager.SaveScene(scene, ScenePath);
            // The build's only scene, which the match starts in
            EditorBuildSettings.scenes = new[] { new EditorBuildSettingsScene(ScenePath, true) };
            AssetDatabase.SaveAssets();
            Debug.Log($"[setup] Fixed Timestep {Time.fixedDeltaTime}, gravity {Physics.gravity}, layer {LayerMask.LayerToName(Ghost)} " +
                      $"{(Physics.GetIgnoreLayerCollision(0, Ghost) ? "passes" : "meets")} Default");
            // The Touches scene, which no test of this scene's reads (TouchesSetup.cs)
            TouchesSetup.Make();
            // The Controller scene, whose walkers have a CharacterController each (ControllerSetup.cs)
            ControllerSetup.Make();
            // The Hits scene, whose scripts on child colliders' objects hear what Unity's own do (HitsSetup.cs)
            HitsSetup.Make();
            // The Speeds scene, whose objects come at a crate each way one moves (SpeedsSetup.cs)
            SpeedsSetup.Make();
            // The Stays scene, whose scripts hear the Stays Unity's own beside them hear (StaysSetup.cs)
            StaysSetup.Make();
            // The Switches scene, whose colliders another object's code changes (SwitchesSetup.cs)
            SwitchesSetup.Make();
            // The ActiveParts scene, children of a body turned off and on by code (ActivePartsSetup.cs)
            ActivePartsSetup.Make();
            // The Follows scene, whose code moves and sizes objects that have colliders (FollowsSetup.cs)
            FollowsSetup.Make();
            // The Sizes scene, whose code sets its colliders' own sizes (SizesSetup.cs)
            SizesSetup.Make();
            // The Sweeps scene, whose code asks what a body would meet each way (SweepsSetup.cs)
            SweepsSetup.Make();
            // The Bodies scene, whose bodies are the package's PurrRigidbody (BodiesSetup.cs)
            BodiesSetup.Make();
            // The Joints3D scene, a ball on each of the package's 3D joints beside its twin on Unity's (Joints3DSetup.cs)
            Joints3DSetup.Make();
            // The Wheels scene, cars on the match's wheels beside their twins on Unity's (WheelsSetup.cs)
            WheelsSetup.Make();
            // The Pedals scene, cars driven through their PurrCar (PedalsSetup.cs)
            PedalsSetup.Make();
            // The Animator scene, whose fighter the match's animator plays (AnimatorSetup.cs)
            AnimatorSetup.Make();
            // The Hitboxes scene, figures whose clips set their hitboxes and their fields (HitboxesSetup.cs)
            HitboxesSetup.Make();
            // The KeptMeshes scene, whose MeshColliders' meshes are kept in the scene and a prefab (KeptMeshesSetup.cs)
            KeptMeshesSetup.Make();
            // The Made scene, whose code spawns bodies and says what they are on the lines after (MadeSetup.cs)
            MadeSetup.Make();

            // The Packaged scene, of a package's prefabs (PackagedSetup.cs)
            PackagedSetup.Make();
        }

        // A rig of the joints: an object with a Rigidbody at `at`, which UnityOnlyPhysics keeps Unity's own where it's
        // the Unity twin
        // The mesh of one of Unity's primitives (GameObject > 3D Object), as a MeshFilter of one has it
        static Mesh PrimitiveMesh(PrimitiveType type)
        {
            var made = GameObject.CreatePrimitive(type);
            var mesh = made.GetComponent<MeshFilter>().sharedMesh;
            Object.DestroyImmediate(made);
            return mesh;
        }

        // The scene's objects are made with Unity's own Rigidbody and joints, a rig and the twin that stays Unity's by
        // the same lines; before the scene is saved, each that no UnityOnlyPhysics keeps Unity's is made the package's
        // of its name (PurrRigidbody, PurrHingeJoint...), with its values: the match's bodies are those
        internal static void Simulated(UnityEngine.SceneManagement.Scene scene)
        {
            PurrBodies.MakeSimulated(scene.GetRootGameObjects());
        }

        static GameObject Rigged(string name, Vector3 at, string suffix)
        {
            var rig = new GameObject(name);
            rig.transform.localPosition = at;
            rig.AddComponent<Rigidbody>();
            if (suffix == "Unity") rig.AddComponent<UnityOnlyPhysics>();
            return rig;
        }

        // A rig on a ConfigurableJoint to the world whose Axis is `axis`: a box half a meter across that slides along it,
        // or a stick a meter tall that turns about it alone or every way (a ball joint), every other motion Locked
        static ConfigurableJoint Driven(string name, Vector3 at, string suffix, Vector3 axis, bool slides, bool ball)
        {
            var rig = Rigged(name, at, suffix);
            rig.AddComponent<BoxCollider>().size = slides ? new Vector3(0.5f, 0.5f, 0.5f) : new Vector3(0.2f, 1, 0.2f);
            var joint = rig.AddComponent<ConfigurableJoint>();
            joint.axis = axis;
            joint.xMotion = slides ? ConfigurableJointMotion.Free : ConfigurableJointMotion.Locked;
            joint.yMotion = joint.zMotion = ConfigurableJointMotion.Locked;
            joint.angularXMotion = slides ? ConfigurableJointMotion.Locked : ConfigurableJointMotion.Free;
            joint.angularYMotion = joint.angularZMotion = ball ? ConfigurableJointMotion.Free : ConfigurableJointMotion.Locked;
            return joint;
        }
    }
}
