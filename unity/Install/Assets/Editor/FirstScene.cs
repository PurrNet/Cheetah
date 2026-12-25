using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

// What someone does next in the editor, done here from a batch run (unity/tests/install.mjs): a new scene with
// Unity's camera and light, an object with the Walker on it, saved, and made the scene a build starts in.
//   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod FirstScene.Make
public static class FirstScene
{
    const string ScenePath = "Assets/Scenes/SampleScene.unity";

    public static void Make()
    {
        Directory.CreateDirectory("Assets/Scenes");
        AssetDatabase.Refresh();
        var scene = EditorSceneManager.NewScene(NewSceneSetup.DefaultGameObjects, NewSceneMode.Single);
        new GameObject("Walker").AddComponent<Walker>();
        EditorSceneManager.SaveScene(scene, ScenePath);
        EditorBuildSettings.scenes = new[] { new EditorBuildSettingsScene(ScenePath, true) };
        AssetDatabase.SaveAssets();
    }
}
