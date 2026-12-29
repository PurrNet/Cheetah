using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // How the Patrons scene and the Patron prefab were made: through Unity's own API, as AtticSetup.cs makes the Attic, so
    // every byte of them and of their .meta files is Unity's. Run again when what their classes hold changes, in a batch
    // editor, and commit what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.PatronsSetup.Make
    // The scene is not in Build Settings: the tests open it by its path (PlayerObjectsTests.cs).
    public static class PatronsSetup
    {
        public static void Make()
        {
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var patron = new GameObject("Patron").AddComponent<Patron>();
            var prefab = PrefabUtility.SaveAsPrefabAsset(patron.gameObject, "Assets/Prefabs/Patron.prefab").GetComponent<Patron>();
            Object.DestroyImmediate(patron.gameObject);
            new GameObject("Clerk").AddComponent<Clerk>().patronPrefab = prefab;
            EditorSceneManager.SaveScene(scene, "Assets/Scenes/Patrons.unity");
            AssetDatabase.SaveAssets();
        }
    }
}
