using PurrNet.Cheetah.Authoring.Duel;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

// How the project's scene was made. Run again in a batch editor and commit what it writes:
//   node unity/tests/run.mjs --project unity/Duel --setup --editor <Unity executable> --purr <purr> --purrnet <PurrNet> --work <folder>
public static class Setup
{
    public static void Make()
    {
        System.IO.Directory.CreateDirectory("Assets/Scenes");
        AssetDatabase.Refresh();
        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        // Its match starts as Play does
        var runner = new GameObject("Purr").AddComponent<PurrRunner>();
        runner.tickRate = 60;
        runner.arguments = "--start";
        var red = new GameObject("Red").AddComponent<Player>();
        new GameObject("Blue").AddComponent<Player>().health = 30;
        new GameObject("Hud").AddComponent<Hud>().target = red;
        const string path = "Assets/Scenes/Duel.unity";
        EditorSceneManager.SaveScene(scene, path);
        EditorBuildSettings.scenes = new[] { new EditorBuildSettingsScene(path, true) };
        AssetDatabase.SaveAssets();
    }
}
