using System.Collections.Generic;
using System.IO;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard2D.Editor
{
    // How the Turned2D scene was made, through Unity's own API: the simulation's at
    // x = 0 (Turner2D) and Unity's own at x = 40 (UnityTurner2D, every object kept Unity's by UnityOnlyPhysics). On
    // each: a floor whose top is at y = 0; a one-way platform (a PlatformEffector2D, its BoxCollider2D Used By Effector)
    // 4 wide and half a meter thick whose middle is 3 up, with a Turner2D (or UnityTurner2D) that turns it at its 100th
    // step; a TurnCrate, a meter wide, dropped onto it from 5 up, asleep there long before the turn. Setup.Make makes it:
    // `run.mjs --setup`, then copy Assets/Scenes/Turned2D.unity and its .meta back. Not in Build Settings: its test opens
    // it by its path.
    public static class TurnedSetup2D
    {
        const string ScenePath = "Assets/Scenes/Turned2D.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            foreach (var (prefix, x) in new[] { ("", 0f), ("Unity", 40f) })
            {
                var made = new List<GameObject>();
                GameObject Made(string name, Vector3 at)
                {
                    var item = new GameObject(prefix + name);
                    item.transform.localPosition = at;
                    made.Add(item);
                    return item;
                }

                Made("TurnFloor", new Vector3(x, -0.5f, 0)).AddComponent<BoxCollider2D>().size = new Vector2(30, 1);
                var platform = Made("TurnPlatform", new Vector3(x, 3, 0));
                var box = platform.AddComponent<BoxCollider2D>();
                box.size = new Vector2(4, 0.5f);
                box.usedByEffector = true;
                platform.AddComponent<PlatformEffector2D>();
                if (prefix == "") platform.AddComponent<Turner2D>();
                else platform.AddComponent<UnityTurner2D>();
                var crate = Made("TurnCrate", new Vector3(x, 5, 0));
                crate.AddComponent<BoxCollider2D>();
                crate.AddComponent<Rigidbody2D>();
                if (prefix != "")
                    foreach (var item in made) item.AddComponent<UnityOnlyPhysics>();
            }
            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
