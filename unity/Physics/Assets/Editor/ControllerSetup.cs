using System.IO;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using PurrCharacterController = PurrNet.Cheetah.PurrCharacterController;

namespace Yard.Editor
{
    // How the Controller scene was made, through Unity's own API, so every byte of it and of its .meta file is Unity's:
    // five lanes 4 meters apart along x, each a Walker (Assets/Game/Walker.cs, and Footing beside it) with a
    // CharacterController of Unity's defaults but its center, a meter up so that its feet are at its object, at z 0, and
    // a wall across the lane at z 8 that it walks into. The floor's lane has nothing more; the gentle one a slope of 30
    // degrees, under the controller's limit of 45, from z 2 up to a ledge 1.5 high; the steep one a slope of 60 from z 3
    // up to one 3 high; the step's a step 0.25 high, under its offset of 0.3, from z 3; and the ledge's walker starts on
    // a ledge 2 high that ends at z 3, and walks off it onto the floor. 100 meters off along x, the same lanes under an
    // object that UnityOnlyPhysics keeps Unity's own, each with a UnityWalker on Unity's own CharacterController. Behind the
    // lanes, a Pacer (Assets/Game/Pacer.cs) on the package's PurrCharacterController, twice the size, a meter over the
    // floor at z -5, and a wall across its way whose face is at z -9. Setup.Make makes it after the Touches scene, so `run.mjs --setup` makes it: copy Assets/Scenes/Controller.unity and its .meta
    // back. Not in Build Settings: its tests open it by its path (Assets/Tests/Play/ControllerTests.cs).
    public static class ControllerSetup
    {
        const string ScenePath = "Assets/Scenes/Controller.unity";
        const float Thickness = 0.5f;

        public static readonly string[] Lanes = { "Floor", "Gentle", "Steep", "Step", "Ledge" };

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            Course(null, "");
            Block(null, "PacerWall", new Vector3(0, 2.5f, -9.5f), new Vector3(3, 5, 1));
            var pacer = new GameObject("Pacer");
            pacer.transform.localPosition = new Vector3(0, 1.08f, -5);
            pacer.transform.localScale = new Vector3(2, 2, 2);
            pacer.AddComponent<PurrCharacterController>().center = new Vector3(0, 1, 0);
            pacer.AddComponent<Pacer>();
            var unity = new GameObject("UnityCourse");
            unity.transform.localPosition = new Vector3(100, 0, 0);
            unity.AddComponent<UnityOnlyPhysics>();
            Course(unity.transform, "Unity");
            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }

        // The floor, the five lanes and their walkers, under `parent` (none for the simulation's), each name after `prefix`
        static void Course(Transform parent, string prefix)
        {
            // The floor, its top at y 0, from x -4 to 20 and z -10 to 14
            Block(parent, prefix + "Floor", new Vector3(8, -0.5f, 2), new Vector3(24, 1, 24));
            for (var i = 0; i < Lanes.Length; i++)
            {
                var x = 4f * i;
                Block(parent, prefix + Lanes[i] + "Wall", new Vector3(x, 2.5f, 8.5f), new Vector3(3, 5, 1));
                var feet = 0f;
                switch (Lanes[i])
                {
                    case "Gentle":
                        Slope(parent, prefix + "GentleSlope", x, 2, 30, 1.5f);
                        break;
                    case "Steep":
                        Slope(parent, prefix + "SteepSlope", x, 3, 60, 3);
                        break;
                    case "Step":
                        Block(parent, prefix + "Step", new Vector3(x, 0.125f, 5.5f), new Vector3(3, 0.25f, 5));
                        break;
                    case "Ledge":
                        Block(parent, prefix + "Ledge", new Vector3(x, 1, -0.5f), new Vector3(3, 2, 7));
                        feet = 2;
                        break;
                }
                Walker(parent, prefix + Lanes[i] + "Walker", new Vector3(x, feet + 0.08f, 0), prefix == "Unity");
            }
        }

        // A box of `size` at `at`, of no Rigidbody, so scenery
        static GameObject Block(Transform parent, string name, Vector3 at, Vector3 size)
        {
            var block = new GameObject(name);
            block.transform.SetParent(parent, false);
            block.transform.localPosition = at;
            block.AddComponent<BoxCollider>().size = size;
            return block;
        }

        // A slope across the lane at x, of `degrees`, from the floor at z `from` up to `rise`, and a ledge at its top from
        // there to the wall: a box half a meter thick turned about x, its top face the slope
        static void Slope(Transform parent, string name, float x, float from, float degrees, float rise)
        {
            var run = rise / Mathf.Tan(degrees * Mathf.Deg2Rad);
            var length = rise / Mathf.Sin(degrees * Mathf.Deg2Rad);
            var slope = new GameObject(name);
            slope.transform.SetParent(parent, false);
            slope.transform.localRotation = Quaternion.Euler(-degrees, 0, 0);
            slope.transform.localPosition = new Vector3(x, rise / 2, from + run / 2) - slope.transform.localRotation * Vector3.up * (Thickness / 2);
            slope.AddComponent<BoxCollider>().size = new Vector3(3, Thickness, length);
            var top = from + run;
            Block(parent, name + "Top", new Vector3(x, rise / 2, (top + 8) / 2), new Vector3(3, rise, 8 - top));
        }

        // A walker, its feet at `at`, with a CharacterController whose center is a meter up: the simulation's Walker and
        // Footing, or Unity's own UnityWalker
        static void Walker(Transform parent, string name, Vector3 at, bool unity)
        {
            var walker = new GameObject(name);
            walker.transform.SetParent(parent, false);
            walker.transform.localPosition = at;
            walker.AddComponent<CharacterController>().center = new Vector3(0, 1, 0);
            if (unity)
            {
                walker.AddComponent<UnityWalker>();
                return;
            }
            walker.AddComponent<global::Walker>();
            walker.AddComponent<Footing>();
        }
    }
}
