using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // How the Dock scene and its Cargo prefab were made: through Unity's own API, as NapsSetup.cs makes the Naps scene,
    // so every byte of them and of their .meta files is Unity's. Run again when Cargo.cs or CargoLid.cs changes what it
    // holds, in a batch editor, and commit what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.DockSetup.Make
    // The scene is not in Build Settings: its tests open it by its path (MoveScenesTests.cs).
    public static class DockSetup
    {
        const string ScenePath = "Assets/Scenes/Dock.unity", PrefabPath = "Assets/Prefabs/Cargo.prefab";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            var made = new GameObject("Cargo");
            made.AddComponent<Cargo>();
            var prefab = PrefabUtility.SaveAsPrefabAsset(made, PrefabPath).GetComponent<Cargo>();
            Object.DestroyImmediate(made);

            var cargo = new GameObject("Cargo").AddComponent<Cargo>();
            cargo.prefab = prefab;
            cargo.transform.position = new Vector3(3, 0, 0);
            var lid = new GameObject("Lid").AddComponent<CargoLid>();
            lid.transform.SetParent(cargo.transform, false);
            lid.transform.localPosition = new Vector3(0, 1, 0);
            new GameObject("Plain").transform.SetParent(cargo.transform, false); // No entity: it goes along in Unity

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
