using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // How the Layers scene was made: through Unity's own API, as NapsSetup.cs makes the Naps scene, so every byte of it
    // and of its .meta file is Unity's. The Mover's code puts it on Water in its 30th tick and back on Default in its
    // 60th (1 and 2 seconds in); the Kept is saved on Ignore Raycast, and its code never sets its layer. Run again when
    // Layerer.cs changes what it holds, in a batch editor, and commit what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.LayersSetup.Make
    // The scene is not in Build Settings: its tests open it by its path (LayersTests.cs).
    public static class LayersSetup
    {
        const string ScenePath = "Assets/Scenes/Layers.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            var mover = new GameObject("Mover").AddComponent<Layerer>();
            mover.moveAt = 30;
            mover.backAt = 60;
            var kept = new GameObject("Kept").AddComponent<Layerer>();
            kept.gameObject.layer = LayerMask.NameToLayer("Ignore Raycast");

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
