using System.Collections.Generic;
using System.IO;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard.Editor
{
    // How the Hits scene was made, through Unity's own API: scripts on child colliders'
    // objects, the simulation's at x = 0 (Hearer) and Unity's own at x = 40 (UnityHearer, every object kept Unity's by
    // UnityOnlyPhysics). On each: a floor whose top is at y = 0; a kinematic Carrier 2 up with no collider of its own and
    // a child Edge, a trigger a meter across, which a ball a half meter across falls through from 5 up; a Hiker, a body
    // with a box a meter across, and under it a child Boot, a solid box 0.8 by 0.2 by 0.8, which fall from 4 up through
    // a Zone, a trigger of no body 1.5 up, onto the floor. A Hearer (or UnityHearer) on the Carrier, the Edge, the ball,
    // the Hiker and the Boot. Setup.Make makes it after the Controller scene, so `run.mjs --setup` makes it: copy
    // Assets/Scenes/Hits.unity and its .meta back. Not in Build Settings: its test opens it by its path
    // (Assets/Tests/Play/HitsTests.cs).
    public static class HitsSetup
    {
        const string ScenePath = "Assets/Scenes/Hits.unity";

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

                Made("HitsFloor", null, new Vector3(x, -0.5f, 0)).AddComponent<BoxCollider>().size = new Vector3(30, 1, 10);
                var carrier = Made("Carrier", null, new Vector3(x, 2, 0));
                carrier.AddComponent<Rigidbody>().isKinematic = true;
                var edge = Made("Edge", carrier.transform, Vector3.zero);
                edge.AddComponent<BoxCollider>().isTrigger = true;
                var ball = Made("HitBall", null, new Vector3(x, 5, 0));
                ball.AddComponent<SphereCollider>().radius = 0.25f;
                ball.AddComponent<Rigidbody>();
                var zone = Made("Zone", null, new Vector3(x + 5, 1.5f, 0)).AddComponent<BoxCollider>();
                zone.size = new Vector3(2, 0.5f, 2);
                zone.isTrigger = true;
                var hiker = Made("Hiker", null, new Vector3(x + 5, 4, 0));
                hiker.AddComponent<BoxCollider>();
                hiker.AddComponent<Rigidbody>();
                var boot = Made("Boot", hiker.transform, new Vector3(0, -0.6f, 0));
                boot.AddComponent<BoxCollider>().size = new Vector3(0.8f, 0.2f, 0.8f);
                foreach (var hearing in new[] { carrier, edge, ball, hiker, boot })
                {
                    if (prefix == "") hearing.AddComponent<Hearer>();
                    else hearing.AddComponent<UnityHearer>();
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
