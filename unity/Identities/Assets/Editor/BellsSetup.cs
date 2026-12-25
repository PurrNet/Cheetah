using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // How the Bells scene was made: through Unity's own API, as NapsSetup.cs makes the Naps scene, so every byte of it
    // and of its .meta file is Unity's. A Bell, a Ringer that references it and a BellHud that references it. Run again
    // when Bell.cs, Ringer.cs or BellHud.cs change what they hold, in a batch editor, and commit what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.BellsSetup.Make
    // The scene is not in Build Settings: its tests open it by its path (BellsTests.cs).
    public static class BellsSetup
    {
        const string ScenePath = "Assets/Scenes/Bells.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            var bell = new GameObject("Bell").AddComponent<Bell>();
            var ringer = new GameObject("Ringer").AddComponent<Ringer>();
            ringer.bell = bell;
            var hud = new GameObject("Hud").AddComponent<BellHud>();
            hud.bell = bell;

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
