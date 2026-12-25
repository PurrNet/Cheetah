using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // How the Strays scene was made: through Unity's own API, as NapsSetup.cs makes the Naps scene, so every byte of it
    // and of its .meta file is Unity's. The Stray names the Fading, which destroys itself half a second in, as its
    // `target`, and leaves `nobody` unset. Run again when Stray.cs or Fading.cs changes what it holds, in a batch
    // editor, and commit what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.StraysSetup.Make
    // The scene is not in Build Settings: its test opens it by its path (StraysTests.cs).
    public static class StraysSetup
    {
        const string ScenePath = "Assets/Scenes/Strays.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            var fading = new GameObject("Fading").AddComponent<Fading>();
            var stray = new GameObject("Stray").AddComponent<Stray>();
            stray.target = fading;

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
