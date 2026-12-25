using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // How the Shades scene was made: through Unity's own API, as NapsSetup.cs makes the Naps scene, so every byte of it
    // and of its .meta file is Unity's. A Shade whose `lamp` is the Lamp, an entity's object (a Mover that stands
    // still). Run again when Shade.cs changes what it holds, in a batch editor, and commit what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.ShadesSetup.Make
    // The scene is not in Build Settings: its tests open it by its path (ShadesTests.cs).
    public static class ShadesSetup
    {
        const string ScenePath = "Assets/Scenes/Shades.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            var lamp = new GameObject("Lamp");
            lamp.AddComponent<Mover>();
            var shade = new GameObject("Shade").AddComponent<Shade>();
            shade.lamp = lamp;

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
