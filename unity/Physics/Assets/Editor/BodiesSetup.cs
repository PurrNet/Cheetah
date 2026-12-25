using PurrNet.Cheetah;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard.Editor
{
    // How the Bodies scene was made, through Unity's own API: objects whose body is the package's PurrRigidbody, with
    // Unity's colliders and no Rigidbody of Unity's. A floor of a BoxCollider, scenery;
    // a Stone with a SphereCollider and a PurrRigidbody 5 meters up and no script, which falls, and a Dial that reads
    // it (plain C#); a Puck of 2 kilograms that floats, which its own code pushes (Puck); and a Towed ball the same,
    // which the Leash pulls through the PurrRigidbody the Inspector gave it. And the package's joints, on such bodies:
    // a Swing, a ball on a PurrHingeJoint to the world, added by the joint alone (which
    // brings its PurrRigidbody); two boxes, WeldedTo held to Welded by a PurrFixedJoint; and a Wheel on a
    // PurrHingeJoint about its middle whose motor its own code turns on (Turner). Setup.Make makes it after the Physics
    // scene, so `run.mjs --setup` makes both: copy Assets/Scenes/Bodies.unity and its .meta back. Not in Build
    // Settings: its tests open it by its path (Assets/Tests/Play/BodiesTests.cs).
    public static class BodiesSetup
    {
        const string ScenePath = "Assets/Scenes/Bodies.unity";

        public static void Make()
        {
            System.IO.Directory.CreateDirectory("Assets/Scenes"); // (PurrNet.Cheetah has a Directory of its own)
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            var floor = new GameObject("Floor");
            floor.transform.localPosition = new Vector3(0, -0.5f, 0);
            floor.transform.localScale = new Vector3(20, 1, 20);
            floor.AddComponent<BoxCollider>();

            var stone = Ball("Stone", new Vector3(0, 5, 0));
            new GameObject("Dial").AddComponent<Dial>().watched = stone;

            var puck = Ball("Puck", new Vector3(-5, 3, 5));
            puck.mass = 2;
            puck.useGravity = false;
            puck.gameObject.AddComponent<Puck>();

            var towed = Ball("Towed", new Vector3(-6, 3, 1));
            towed.mass = 2;
            towed.useGravity = false;
            var leash = new GameObject("Leash");
            leash.transform.localPosition = new Vector3(-6, 0, 1);
            leash.AddComponent<Leash>().target = towed;

            // A pendulum: a ball half a meter across on a hinge about z to the world, 1.5 meters along x and 1.5 down
            // from its pivot, so it swings from 45 degrees. The joint is added and nothing else: it requires its body
            var swing = new GameObject("Swing");
            swing.transform.localPosition = new Vector3(6.5f, 7.5f, 5);
            swing.AddComponent<SphereCollider>().radius = 0.25f;
            var hinge = swing.AddComponent<PurrHingeJoint>();
            hinge.anchor = new Vector3(-1.5f, 1.5f, 0);
            hinge.axis = new Vector3(0, 0, 1);

            // Two boxes of a meter 1.5 apart, the second welded to the first, which fall onto the floor as one
            var welded = Box("Welded", new Vector3(4, 3, -5), new Vector3(1, 1, 1));
            Box("WeldedTo", new Vector3(5.5f, 3, -5), new Vector3(1, 1, 1)).gameObject.AddComponent<PurrFixedJoint>().connectedBody = welded;

            // A wheel on a hinge about z at its middle, to the world, with no motor: its code turns one on (Turner)
            var wheel = Box("Wheel", new Vector3(-4, 8, -6), new Vector3(1, 1, 0.2f));
            wheel.gameObject.AddComponent<PurrHingeJoint>().axis = new Vector3(0, 0, 1);
            wheel.gameObject.AddComponent<Turner>();

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }

        // A ball a meter across at `at` whose body is a PurrRigidbody, as the component is added: 1 kilogram, gravity on
        static PurrRigidbody Ball(string name, Vector3 at)
        {
            var ball = new GameObject(name);
            ball.transform.localPosition = at;
            ball.AddComponent<SphereCollider>();
            return ball.AddComponent<PurrRigidbody>();
        }

        // A box of `size` at `at` whose body is a PurrRigidbody
        static PurrRigidbody Box(string name, Vector3 at, Vector3 size)
        {
            var box = new GameObject(name);
            box.transform.localPosition = at;
            box.AddComponent<BoxCollider>().size = size;
            return box.AddComponent<PurrRigidbody>();
        }
    }
}
