using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // How the Naps scene was made: through Unity's own API, as GatesSetup.cs makes the Gates scene, so every byte of it
    // and of its .meta file is Unity's. The Napper turns the Sleeper on in its 90th tick and itself off in its 150th (3
    // and 5 seconds in); the Sleeper is saved off, with a Napper that never naps and 7 ticks, and each has a Pulse. The
    // Candle's script is saved disabled, and the Napper turns it on in its 60th tick (2 seconds in). Run again when
    // Napper.cs or Candle.cs changes what it holds, in a batch editor, and commit what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.NapsSetup.Make
    // The scene is not in Build Settings: its tests open it by its path (NapsTests.cs).
    public static class NapsSetup
    {
        const string ScenePath = "Assets/Scenes/Naps.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            var sleeper = new GameObject("Sleeper").AddComponent<Napper>();
            sleeper.ticks = 7;
            sleeper.gameObject.AddComponent<Pulse>();
            sleeper.gameObject.SetActive(false);
            var candle = new GameObject("Candle").AddComponent<Candle>();
            candle.enabled = false;
            var napper = new GameObject("Napper").AddComponent<Napper>();
            napper.wakeAt = 90;
            napper.napAt = 150;
            napper.lightAt = 60;
            napper.sleeper = sleeper;
            napper.candle = candle;
            napper.gameObject.AddComponent<Pulse>();

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
