using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // How the Stops scene was made: through Unity's own API, as AimSetup.cs makes the Aim scene, so every byte of it and
    // of its .meta file is Unity's. A Lantern, and a Snuffer that stops its coroutines. Run again when Lantern.cs or
    // Snuffer.cs changes what it holds, in a batch editor, and commit what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.StopsSetup.Make
    // The scene is not in Build Settings: the game starts in the Arena, and StopsTests.cs opens it by its path.
    public static class StopsSetup
    {
        const string ScenePath = "Assets/Scenes/Stops.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            var lantern = new GameObject("Lantern").AddComponent<Lantern>();
            new GameObject("Snuffer").AddComponent<Snuffer>().lantern = lantern;

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
