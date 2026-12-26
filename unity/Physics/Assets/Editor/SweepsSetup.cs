using System.IO;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard.Editor
{
    // How the Sweeps scene was made, through Unity's own API: a body of a box and a ball under it, turned 30 degrees and
    // touching a floor, with something each way, the simulation's at the origin (Sweeper) and Unity's own 60 along x
    // and z (UnitySweeper, kept Unity's by UnityOnlyPhysics), so a sweep without end from one misses the other. Nothing moves. Setup.Make makes it, so `run.mjs --setup` does:
    // copy Assets/Scenes/Sweeps.unity and its .meta back. Not in Build Settings: its test opens it by its path
    // (Assets/Tests/Play/SweepsTests.cs).
    public static class SweepsSetup
    {
        const string ScenePath = "Assets/Scenes/Sweeps.unity";
        const int Ghost = 8; // Setup.cs: the layer Default's colliders pass

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            foreach (var (prefix, x) in new[] { ("", 0f), ("Unity", 60f) })
            {
                GameObject Make(string name, Vector3 at)
                {
                    var made = new GameObject(prefix + name);
                    made.transform.position = new Vector3(x, 0, x) + at;
                    if (prefix == "Unity") made.AddComponent<UnityOnlyPhysics>();
                    return made;
                }
                void Box(string name, Vector3 at, Vector3 size, Quaternion turn, int layer = 0)
                {
                    var made = Make(name, at);
                    made.transform.rotation = turn;
                    made.layer = layer;
                    made.AddComponent<BoxCollider>().size = size;
                }

                var sweeper = Make("Sweeper", Vector3.zero);
                sweeper.transform.rotation = Quaternion.Euler(0, 30, 0);
                var body = sweeper.AddComponent<Rigidbody>();
                body.useGravity = false;
                body.isKinematic = true;
                sweeper.AddComponent<BoxCollider>();
                var arm = new GameObject(prefix + "Arm");
                arm.transform.SetParent(sweeper.transform, false);
                arm.transform.localPosition = new Vector3(1, 2, 0);
                arm.AddComponent<SphereCollider>();
                if (prefix == "Unity") sweeper.AddComponent<UnitySweeper>();
                else sweeper.AddComponent<Sweeper>();

                Box("Floor", new Vector3(0, -1, 0), new Vector3(24, 1, 24), Quaternion.identity);
                Box("Wall", new Vector3(6, 2, 0), new Vector3(1, 6, 6), Quaternion.identity);
                Box("GhostWall", new Vector3(0, 2, 3), new Vector3(4, 6, 1), Quaternion.identity, Ghost);
                Box("Slope", new Vector3(0, 0, 8), new Vector3(10, 10, 1), Quaternion.Euler(20, 0, 0));
                Box("Ceiling", new Vector3(0, 8, 0), new Vector3(24, 1, 24), Quaternion.identity);
                var coin = Make("Coin", new Vector3(3, 0, 0)).AddComponent<SphereCollider>();
                (coin.radius, coin.isTrigger) = (0.75f, true);
                Make("Ball", new Vector3(-4, 0, 0.2f)).AddComponent<SphereCollider>();
                var log = Make("Log", new Vector3(0, 0, -4)).AddComponent<CapsuleCollider>();
                (log.height, log.direction) = (4, 0);
            }
            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
