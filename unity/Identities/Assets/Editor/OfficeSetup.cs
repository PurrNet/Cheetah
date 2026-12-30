using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // How the Office scene and the Core and Foyer prefabs were made, as AtticSetup.cs makes the Attic. Run again when what
    // their classes hold changes, in a batch editor, and commit what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.OfficeSetup.Make
    // The scene is not in Build Settings: the tests open it by its path (OfficeTests.cs), and a player that opens in a menu
    // is built with it (PlayerBuilds.cs, -purr-kept).
    public static class OfficeSetup
    {
        const string OfficePath = "Assets/Scenes/Office.unity";
        const string CorePath = "Assets/Prefabs/Core.prefab", FoyerPath = "Assets/Prefabs/Foyer.prefab";

        static T Under<T>(string name, Transform parent, Vector3 at) where T : Component
        {
            var made = new GameObject(name).AddComponent<T>();
            made.transform.SetParent(parent, false);
            made.transform.localPosition = at;
            return made;
        }

        public static void Make()
        {
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            // The managers, under a root that is no entity
            var core = new GameObject("Core");
            Under<Radio>("Radio", core.transform, new Vector3(0, 0, 0));
            Under<Steward>("Steward", core.transform, new Vector3(1, 0, 0));
            var janitor = Under<Janitor>("Janitor", core.transform, new Vector3(2, 0, 0));
            janitor.bucket = Under<Drawer>("Bucket", janitor.transform, new Vector3(0, 1, 0));
            var corePrefab = PrefabUtility.SaveAsPrefabAsset(core, CorePath);
            Object.DestroyImmediate(core);

            var foyer = new GameObject("Foyer").AddComponent<Foyer>();
            Under<Doorman>("Doorman", foyer.transform, new Vector3(0, 1, 0));
            var foyerPrefab = PrefabUtility.SaveAsPrefabAsset(foyer.gameObject, FoyerPath).GetComponent<Foyer>();
            Object.DestroyImmediate(foyer.gameObject);

            new GameObject("Keeper").AddComponent<AtticKeeper>();
            new GameObject("Bursar").AddComponent<Bursar>().foyerPrefab = foyerPrefab;
            ((GameObject)PrefabUtility.InstantiatePrefab(corePrefab, scene)).transform.position = new Vector3(0, 0, 10);
            Under<Porter>("Porter", null, new Vector3(3, 0, 0));
            ((Foyer)PrefabUtility.InstantiatePrefab(foyerPrefab, scene)).transform.position = new Vector3(4, 0, 0);
            EditorSceneManager.SaveScene(scene, OfficePath);
            AssetDatabase.SaveAssets();
        }
    }
}
