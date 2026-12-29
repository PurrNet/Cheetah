using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // How the Attic and Loft scenes and the Trunk and Drawer prefabs were made: through Unity's own API, as DockSetup.cs
    // makes the Dock scene, so every byte of them and of their .meta files is Unity's. Run again when what their classes
    // hold changes, in a batch editor, and commit what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.AtticSetup.Make
    // The scenes are not in Build Settings: the tests open them by their paths (KeptTests.cs), and a player that opens in
    // a menu is built with them (PlayerBuilds.cs, -purr-kept).
    public static class AtticSetup
    {
        const string AtticPath = "Assets/Scenes/Attic.unity", LoftPath = "Assets/Scenes/Loft.unity";
        const string TrunkPath = "Assets/Prefabs/Trunk.prefab", DrawerPath = "Assets/Prefabs/Drawer.prefab";

        static Trunk Trunk(string name, int number, Drawer drawerPrefab)
        {
            var trunk = new GameObject(name).AddComponent<Trunk>();
            trunk.transform.position = new Vector3(number, 0, 0);
            trunk.number = number;
            trunk.drawerPrefab = drawerPrefab;
            trunk.drawer = new GameObject("Drawer").AddComponent<Drawer>();
            trunk.drawer.transform.SetParent(trunk.transform, false);
            trunk.drawer.transform.localPosition = new Vector3(0, 1, 0);
            new GameObject("Plain").transform.SetParent(trunk.transform, false); // No entity: it goes along in Unity
            return trunk;
        }

        static void Keeper(Trunk prefab) => new GameObject("Keeper").AddComponent<AtticKeeper>().trunkPrefab = prefab;

        public static void Make()
        {
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var drawer = new GameObject("Drawer").AddComponent<Drawer>();
            var drawerPrefab = PrefabUtility.SaveAsPrefabAsset(drawer.gameObject, DrawerPath).GetComponent<Drawer>();
            Object.DestroyImmediate(drawer.gameObject);
            var trunk = Trunk("Trunk", 0, drawerPrefab);
            var prefab = PrefabUtility.SaveAsPrefabAsset(trunk.gameObject, TrunkPath).GetComponent<Trunk>();
            Object.DestroyImmediate(trunk.gameObject);

            Keeper(prefab);
            Trunk("Own", 1, drawerPrefab);
            var placed = (Trunk)PrefabUtility.InstantiatePrefab(prefab, scene);
            placed.name = "Placed";
            placed.number = 2;
            placed.transform.position = new Vector3(2, 0, 0);
            var shelf = new GameObject("Shelf").transform; // No entity: a folder of the scene's
            shelf.position = new Vector3(0, 5, 0);
            new GameObject("Lamplet").AddComponent<Lamplet>().transform.SetParent(shelf, false);
            EditorSceneManager.SaveScene(scene, AtticPath);

            scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            Keeper(prefab);
            EditorSceneManager.SaveScene(scene, LoftPath);
            AssetDatabase.SaveAssets();
        }
    }
}
