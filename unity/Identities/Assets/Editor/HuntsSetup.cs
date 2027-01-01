using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // What the Hunts scene holds: a Hunter of the first player who joins and one of the second, and a Banner on the left
    // and one on the right. Run again when Hunter.cs or Banner.cs changes what it holds, in a batch editor, and commit
    // what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.HuntsSetup.Make
    // The scene is not in Build Settings: its tests open it by its path (ShouldPredictTests.cs).
    public static class HuntsSetup
    {
        const string ScenePath = "Assets/Scenes/Hunts.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            new GameObject("Mine").AddComponent<Hunter>();
            new GameObject("Nobodys").AddComponent<Hunter>().seat = 1;
            new GameObject("Left").AddComponent<Banner>().side = -1;
            new GameObject("Right").AddComponent<Banner>();
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
