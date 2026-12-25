using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // How the Sentries scene was made: through Unity's own API, as NapsSetup.cs makes the Naps scene, so every byte of it
    // and of its .meta file is Unity's. One Sentry, whose state machine runs from its first tick. Run again when
    // Sentry.cs changes what it holds, in a batch editor, and commit what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.SentriesSetup.Make
    // The scene is not in Build Settings: its tests open it by its path (SentriesTests.cs).
    public static class SentriesSetup
    {
        const string ScenePath = "Assets/Scenes/Sentries.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            new GameObject("Sentry").AddComponent<Sentry>();
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
