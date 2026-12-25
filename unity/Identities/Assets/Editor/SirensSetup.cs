using System.IO;
using UnityEditor;
using UnityEditor.Events;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.Events;

namespace Identities.Editor
{
    // How the Sirens scene was made: through Unity's own API, as BellsSetup.cs makes the Bells scene, so every byte of it
    // and of its .meta file is Unity's. A Siren whose `onSounded` the Inspector wires to a Warden's `Heard` (a simulated
    // class's method, which the match calls) and to a SirenLight's `Flash` (plain C#, which stays Unity's), both
    // handed the raise's value. Run again when Siren.cs, Warden.cs or SirenLight.cs change what they hold, in a batch
    // editor, and commit what it writes; the build of an editor that opens the project writes the listeners' file
    // (Assets/Game/PurrListeners.g.cs), which is committed with it:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.SirensSetup.Make
    // The scene is not in Build Settings: its tests open it by its path (SirensTests.cs).
    public static class SirensSetup
    {
        const string ScenePath = "Assets/Scenes/Sirens.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            var siren = new GameObject("Siren").AddComponent<Siren>();
            var warden = new GameObject("Warden").AddComponent<Warden>();
            var light = new GameObject("Light").AddComponent<SirenLight>();
            if (siren.onSounded == null) siren.onSounded = new UnityEvent<int>();
            UnityEventTools.AddPersistentListener(siren.onSounded, warden.Heard);
            UnityEventTools.AddPersistentListener(siren.onSounded, light.Flash);

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
