using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

// How the project's prefab and scene were made. Run again in a batch editor and commit what it writes:
//   node unity/tests/run.mjs --project unity/InputActions --setup --editor <Unity executable> --purr <purr> --purrnet <PurrNet> --work <folder>
public static class Setup
{
    public static void Make()
    {
        System.IO.Directory.CreateDirectory("Assets/Prefabs");
        System.IO.Directory.CreateDirectory("Assets/Scenes");
        AssetDatabase.Refresh();
        var made = new GameObject("Tapper");
        made.AddComponent<Tapper>();
        var prefab = PrefabUtility.SaveAsPrefabAsset(made, "Assets/Prefabs/Tapper.prefab");
        Object.DestroyImmediate(made);

        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        new GameObject("InputManager").AddComponent<InputManager>();
        Runner();
        new GameObject("Spawner").AddComponent<Spawner>().playerPrefab = prefab.GetComponent<Tapper>();
        var pause = new GameObject("Pause").AddComponent<MatchPause>();

        var menus = new GameObject("Menus");
        var menu = menus.AddComponent<PauseMenu>();
        menu.match = pause;
        menu.panel = Panel("Paused", menus);
        menus.AddComponent<SettingsMenu>().panel = Panel("Settings", menus);

        const string path = "Assets/Scenes/Actions.unity";
        EditorSceneManager.SaveScene(scene, path);
        EditorBuildSettings.scenes = new[] { new EditorBuildSettingsScene(path, true) };
        MakeReserve();
        AssetDatabase.SaveAssets();
    }

    // Front's fields are set to Back, inactive, and to Mark, inactive and empty at (9, 0, 0) under a plain object; Spare
    // is inactive, and no field is set to it: the search that includes inactive objects finds it. The scene is opened by its path (ReserveTests.cs)
    static void MakeReserve()
    {
        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        Runner();
        var front = new GameObject("Front").AddComponent<Reserve>();
        front.next = new GameObject("Back").AddComponent<Reserve>();
        front.next.gameObject.SetActive(false);
        var yard = new GameObject("Yard");
        yard.transform.localPosition = new Vector3(5, 0, 0);
        front.mark = Panel("Mark", yard).transform;
        front.mark.localPosition = new Vector3(4, 0, 0);
        new GameObject("Spare").AddComponent<Reserve>().gameObject.SetActive(false);
        EditorSceneManager.SaveScene(scene, "Assets/Scenes/Reserve.unity");
    }

    // Its match starts as Play does
    static void Runner()
    {
        var runner = new GameObject("Purr").AddComponent<PurrRunner>();
        runner.tickRate = 60;
        runner.arguments = "--start";
    }

    static GameObject Panel(string name, GameObject under)
    {
        var panel = new GameObject(name);
        panel.transform.SetParent(under.transform);
        panel.SetActive(false);
        return panel;
    }
}
