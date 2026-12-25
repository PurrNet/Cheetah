using System.Collections.Generic;
using System.IO;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard.Editor
{
    // How the Stays scene was made, through Unity's own API: the simulation's at
    // x = 0 (Stayer) and Unity's own at x = 40 (UnityStayer, every object kept Unity's by UnityOnlyPhysics). On each: a
    // floor whose top is at y = 0; a StayCrate, a box a meter across dropped from half a meter up, which lands, rests
    // and sleeps; a StayPair, a body with no collider of its own and two child boxes side by side, dropped beside it
    // (two Stays a step); a StayZone, a trigger of no body 3 meters across, with a StayBall resting on the floor in it.
    // A Stayer (or UnityStayer) on the crate, the pair and the zone. Setup.Make makes it: `run.mjs --setup`, then copy
    // Assets/Scenes/Stays.unity and its .meta back. Not in Build Settings: its test opens it by its path.
    public static class StaysSetup
    {
        const string ScenePath = "Assets/Scenes/Stays.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            foreach (var (prefix, x) in new[] { ("", 0f), ("Unity", 40f) })
            {
                var made = new List<GameObject>();
                GameObject Made(string name, Transform parent, Vector3 at)
                {
                    var item = new GameObject(prefix + name);
                    if (parent != null) item.transform.SetParent(parent, false);
                    item.transform.localPosition = at;
                    made.Add(item);
                    return item;
                }

                Made("StayFloor", null, new Vector3(x, -0.5f, 0)).AddComponent<BoxCollider>().size = new Vector3(30, 1, 10);
                var crate = Made("StayCrate", null, new Vector3(x, 1, 0));
                crate.AddComponent<BoxCollider>();
                crate.AddComponent<Rigidbody>();
                var pair = Made("StayPair", null, new Vector3(x + 4, 0.6f, 0));
                pair.AddComponent<Rigidbody>();
                Made("PairLeft", pair.transform, new Vector3(-0.3f, 0, 0)).AddComponent<BoxCollider>().size = new Vector3(0.5f, 0.5f, 0.5f);
                Made("PairRight", pair.transform, new Vector3(0.3f, 0, 0)).AddComponent<BoxCollider>().size = new Vector3(0.5f, 0.5f, 0.5f);
                var zone = Made("StayZone", null, new Vector3(x + 9, 1.1f, 0)).AddComponent<BoxCollider>();
                zone.size = new Vector3(3, 2, 3);
                zone.isTrigger = true;
                var ball = Made("StayBall", null, new Vector3(x + 9, 0.3f, 0));
                ball.AddComponent<SphereCollider>().radius = 0.25f;
                ball.AddComponent<Rigidbody>();
                foreach (var hearing in new[] { crate, pair, zone.gameObject })
                {
                    if (prefix == "") hearing.AddComponent<Stayer>();
                    else hearing.AddComponent<UnityStayer>();
                }
                if (prefix != "")
                    foreach (var item in made) item.AddComponent<UnityOnlyPhysics>();
            }
            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
