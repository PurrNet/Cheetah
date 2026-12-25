using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // How the Gates scene was made: through Unity's own API, as AimSetup.cs makes the Aim scene, so every byte of it and
    // of its .meta file is Unity's. Two gates: Gate K, given K, "Respawn" and "Ring" in the Inspector, and Gate O, as Gate.cs
    // declares it but tagged Respawn itself; each is the other's visitor. Run again when Gate.cs changes what it holds,
    // in a batch editor, and commit what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.GatesSetup.Make
    // The scene is not in Build Settings: the tests of this scene open it by its path (KeysTests.cs).
    public static class GatesSetup
    {
        const string ScenePath = "Assets/Scenes/Gates.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            var k = new GameObject("Gate K").AddComponent<Gate>();
            k.openKey = KeyCode.K;
            k.passTag = "Respawn";
            k.pushButton = "Ring";
            var o = new GameObject("Gate O").AddComponent<Gate>();
            o.gameObject.tag = "Respawn";
            k.visitor = o.gameObject;
            o.visitor = k.gameObject;

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
