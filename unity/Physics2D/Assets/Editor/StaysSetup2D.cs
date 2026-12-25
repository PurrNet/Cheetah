using System.Collections.Generic;
using System.IO;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard2D.Editor
{
    // How the Stays2D scene was made, through Unity's own API: the simulation's at
    // x = 0 (Stayer2D) and Unity's own at x = 140 (UnityStayer2D, every object kept Unity's by UnityOnlyPhysics), clear of
    // Physics2D.unity's objects, which is opened beside this scene as the test's match starts (at x = 40 Unity's crate began on
    // that scene's Shelf, under its Ledge, in half the launches on 6000.3.8f1 and 6000.3.10f1). On each:
    // a floor whose top is at y = 0; a StayCrate, a box a meter across dropped from half a meter up, which lands, rests
    // and sleeps; a StayPair, a body with no collider of its own and two child boxes side by side, dropped beside it
    // (two Stays a step); a StayZone, a trigger of no body 3 meters across, with a StayBall resting on the floor in it.
    // A Stayer2D (or UnityStayer2D) on the crate, the pair and the zone. Setup.Make makes it: `run.mjs --setup`, then
    // copy Assets/Scenes/Stays2D.unity and its .meta back. Not in Build Settings: its test opens it by its path.
    public static class StaysSetup2D
    {
        const string ScenePath = "Assets/Scenes/Stays2D.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            foreach (var (prefix, x) in new[] { ("", 0f), ("Unity", 140f) })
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

                Made("StayFloor", null, new Vector3(x, -0.5f, 0)).AddComponent<BoxCollider2D>().size = new Vector2(30, 1);
                var crate = Made("StayCrate", null, new Vector3(x, 1, 0));
                crate.AddComponent<BoxCollider2D>();
                crate.AddComponent<Rigidbody2D>();
                var pair = Made("StayPair", null, new Vector3(x + 4, 0.6f, 0));
                pair.AddComponent<Rigidbody2D>();
                Made("PairLeft", pair.transform, new Vector3(-0.3f, 0, 0)).AddComponent<BoxCollider2D>().size = new Vector2(0.5f, 0.5f);
                Made("PairRight", pair.transform, new Vector3(0.3f, 0, 0)).AddComponent<BoxCollider2D>().size = new Vector2(0.5f, 0.5f);
                var zone = Made("StayZone", null, new Vector3(x + 9, 1.1f, 0)).AddComponent<BoxCollider2D>();
                zone.size = new Vector2(3, 2);
                zone.isTrigger = true;
                var ball = Made("StayBall", null, new Vector3(x + 9, 0.3f, 0));
                ball.AddComponent<CircleCollider2D>().radius = 0.25f;
                ball.AddComponent<Rigidbody2D>();
                foreach (var hearing in new[] { crate, pair, zone.gameObject })
                {
                    if (prefix == "") hearing.AddComponent<Stayer2D>();
                    else hearing.AddComponent<UnityStayer2D>();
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
