using System;
using System.IO;
using System.Linq;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using Object = UnityEngine.Object;

namespace Porter.Editor
{
    // The porter's project's two steps in a batch editor (unity/tests/run.mjs --project unity/Porter):
    //   Make: its prefab and scene, through Unity's own API; run again and commit what it writes with
    //     node unity/tests/run.mjs --project unity/Porter --setup --editor <Unity executable> --purr <purr> --work <folder>
    //   Port: Walker made simulated by the package's "Make Simulated" function, called as its menu calls it but with no
    //     window (PurrPort.Port, then PurrPort.Apply), before the game is built; the editor ends with 1 where the port
    //     isn't what it should be, saying why in its log
    public static class Steps
    {
        public const string Script = "Assets/Game/Walker.cs";
        public const string PrefabPath = "Assets/Prefabs/Walker.prefab";
        public const string ScenePath = "Assets/Scenes/Port.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Prefabs");
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            // The prefab, its Walker given values that are none of its defaults (1 and 0)
            var made = new GameObject("Walker");
            var walker = made.AddComponent<Walker>();
            walker.speed = 2.5f;
            walker.steps = 7;
            var prefab = PrefabUtility.SaveAsPrefabAsset(made, PrefabPath);
            Object.DestroyImmediate(made);
            // The scene: the prefab as it is, and once more with a speed of its own, 2 above it
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var first = (GameObject)PrefabUtility.InstantiatePrefab(prefab, scene);
            first.name = "Walker";
            first.transform.localPosition = Vector3.zero;
            var fast = (GameObject)PrefabUtility.InstantiatePrefab(prefab, scene);
            fast.name = "FastWalker";
            fast.transform.localPosition = new Vector3(0, 2, 0);
            fast.GetComponent<Walker>().speed = 4;
            PrefabUtility.RecordPrefabInstancePropertyModifications(fast.GetComponent<Walker>());
            EditorSceneManager.SaveScene(scene, ScenePath);
            EditorBuildSettings.scenes = new[] { new EditorBuildSettingsScene(ScenePath, true) };
            AssetDatabase.SaveAssets();
            Debug.Log("[porter] made the prefab and the scene");
        }

        public static void Port()
        {
            var why = PortAndApply();
            if (why != null) Debug.LogError("[porter] " + why);
            else Debug.Log("[porter] Walker is simulated: ported, written, its .meta as it was");
            EditorApplication.Exit(why == null ? 0 : 1);
        }

        static string PortAndApply()
        {
            var meta = File.ReadAllText(Script + ".meta");
            var before = File.ReadAllText(Script);
            if (before.Contains("SimulatedIdentity")) return $"{Script} is simulated already: the project's copy should be the MonoBehaviour";
            var shown = PurrPort.Port(Script);
            if (shown.Failed) return "the port failed: " + shown.failed;
            Debug.Log("[porter] shown:\n" + shown.json);
            if (shown.code != 3) return $"the port ended with {shown.code}, not 3 (ported with nothing left):\n{shown.json}";
            var file = shown.files.FirstOrDefault(f => f.path == Script);
            if (file == null || !file.changed) return $"the port didn't change {Script}:\n{shown.json}";
            if (File.ReadAllText(Script) != before) return $"{Script} changed before Apply";
            var written = PurrPort.Apply(shown);
            if (!written.Contains(Script)) return $"Apply didn't write {Script}: it wrote {string.Join(", ", written)}";
            var after = File.ReadAllText(Script);
            foreach (var expected in new[] { "public class Walker : SimulatedIdentity", "[Simulate]", "void OnTick()", "using PurrNet.Cheetah;" })
            {
                if (!after.Contains(expected)) return $"{Script} as written has no `{expected}`:\n{after}";
            }
            if (File.ReadAllText(Script + ".meta") != meta) return $"{Script}.meta changed, and with it the script every prefab names";
            return null;
        }
    }
}
