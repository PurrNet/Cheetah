using System.Collections.Generic;
using System.IO;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard2D.Editor
{
    // How the Parts2D scene was made, through Unity's own API: the simulation's at x = 0 (Goalie2D) and Unity's own at
    // x = 40 (UnityGoalie2D, every object kept Unity's by UnityOnlyPhysics). On each: a Goalie of 2 kg 2 up that nothing
    // pulls, with a box a meter across; a Stick 2 along it with a Pad 2 along that, and a Spare 6 along it, saved off, each
    // with a box; a Goal the stick is in, a trigger; a Sign with nothing on it, and a Panel, a RectTransform under
    // another. Only the Goalie and the Goal have a simulated class. Setup.Make makes it: `run.mjs --setup`, then copy
    // Assets/Scenes/Parts2D.unity and its .meta back. Not in Build Settings: its test opens it by its path.
    public static class PartsSetup2D
    {
        const string ScenePath = "Assets/Scenes/Parts2D.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            foreach (var (prefix, x) in new[] { ("", 0f), ("Unity", 40f) })
            {
                var made = new List<GameObject>();
                GameObject Made(string name, Transform parent, Vector3 at, bool box, params System.Type[] with)
                {
                    var item = new GameObject(prefix + name, with);
                    if (parent != null) item.transform.SetParent(parent, false);
                    item.transform.localPosition = at;
                    if (box) item.AddComponent<BoxCollider2D>();
                    made.Add(item);
                    return item;
                }

                var goalie = Made("Goalie", null, new Vector3(x, 2, 0), true);
                var body = goalie.AddComponent<Rigidbody2D>();
                body.mass = 2;
                body.gravityScale = 0;
                var stick = Made("Stick", goalie.transform, new Vector3(2, 0, 0), true);
                var pad = Made("Pad", stick.transform, new Vector3(2, 0, 0), true);
                var spare = Made("Spare", goalie.transform, new Vector3(6, 0, 0), true);
                spare.SetActive(false);
                var sign = Made("Sign", null, new Vector3(x, 8, 0), false);
                var screen = Made("Screen", null, Vector3.zero, false, typeof(RectTransform));
                var panel = Made("Panel", screen.transform, Vector3.zero, false, typeof(RectTransform));
                var goal = Made("Goal", null, new Vector3(x + 2, 1.2f, 0), true);
                goal.GetComponent<BoxCollider2D>().isTrigger = true;
                if (prefix == "")
                {
                    var code = goalie.AddComponent<Goalie2D>();
                    (code.stick, code.pad, code.spare, code.sign, code.panel) = (stick, pad, spare, sign, panel);
                    goal.AddComponent<Goal2D>();
                }
                else
                {
                    var code = goalie.AddComponent<UnityGoalie2D>();
                    (code.stick, code.pad, code.spare, code.sign, code.panel) = (stick, pad, spare, sign, panel);
                    goal.AddComponent<UnityGoal2D>();
                    foreach (var item in made) item.AddComponent<UnityOnlyPhysics>();
                }
            }
            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
