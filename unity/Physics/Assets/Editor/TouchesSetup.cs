using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard.Editor
{
    // How the Touches scene was made, through Unity's own API, so every byte of it and of its .meta file is Unity's: three
    // crates, each a Thud (Assets/Game/Thud.cs) with a BoxCollider and a Rigidbody, 2 meters over a ledge of no
    // Rigidbody, which it lands on. The Shelf's crate lands on the second of its two BoxColliders, which the bake makes a
    // part under the Shelf's entity (BoxCollider_2); the Rack's on the second of three, beside another part; the Plinth's
    // on its BoxCollider, which is its entity's as its SphereCollider is. The ledges' other colliders are 4 meters off
    // along z, where no crate falls. Setup.Make makes it after the Physics scene, so `run.mjs --setup` makes both: copy
    // Assets/Scenes/Touches.unity and its .meta back. Not in Build Settings: its tests open it by its path
    // (Assets/Tests/Play/TouchesTests.cs).
    public static class TouchesSetup
    {
        const string ScenePath = "Assets/Scenes/Touches.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            var shelf = Ledge("Shelf", 0);
            shelf.AddComponent<BoxCollider>().center = new Vector3(0, 0, -4);
            shelf.AddComponent<BoxCollider>();
            Crate("ShelfCrate", 0);

            var rack = Ledge("Rack", 10);
            rack.AddComponent<BoxCollider>().center = new Vector3(0, 0, -4);
            rack.AddComponent<BoxCollider>();
            rack.AddComponent<BoxCollider>().center = new Vector3(0, 0, 4);
            Crate("RackCrate", 10);

            var plinth = Ledge("Plinth", 20);
            plinth.AddComponent<BoxCollider>();
            plinth.AddComponent<SphereCollider>().center = new Vector3(0, 0, -4);
            Crate("PlinthCrate", 20);

            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }

        // A ledge whose top is at y = 0.5 at x, with no collider yet and no Rigidbody, so scenery
        static GameObject Ledge(string name, float x)
        {
            var ledge = new GameObject(name);
            ledge.transform.localPosition = new Vector3(x, 0, 0);
            return ledge;
        }

        // A crate half a meter across 2 meters over the ledge at x, which falls onto it
        static void Crate(string name, float x)
        {
            var crate = new GameObject(name);
            crate.transform.localPosition = new Vector3(x, 2, 0);
            crate.AddComponent<BoxCollider>().size = new Vector3(0.5f, 0.5f, 0.5f);
            crate.AddComponent<Rigidbody>();
            crate.AddComponent<Thud>();
        }
    }
}
