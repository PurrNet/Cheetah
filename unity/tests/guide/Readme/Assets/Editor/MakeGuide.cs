using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

// What the first game (Documentation~/getting-started.md, "Set up the scene") has someone make by hand, made from a batch run:
//   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod MakeGuide.Make
public static class MakeGuide
{
    public static void Make()
    {
        Directory.CreateDirectory("Assets/Scenes");
        AssetDatabase.Refresh();
        var scene = EditorSceneManager.NewScene(NewSceneSetup.DefaultGameObjects, NewSceneMode.Single);
        var cube = GameObject.CreatePrimitive(PrimitiveType.Cube);
        cube.AddComponent<Mover>();
        var player = PrefabUtility.SaveAsPrefabAsset(cube, "Assets/Cube.prefab");
        Object.DestroyImmediate(cube);
        new GameObject("Spawner").AddComponent<Spawner>().playerPrefab = player.GetComponent<Mover>();
        EditorSceneManager.SaveScene(scene, "Assets/Scenes/SampleScene.unity");
        EditorBuildSettings.scenes = new[] { new EditorBuildSettingsScene("Assets/Scenes/SampleScene.unity", true) };
        AssetDatabase.SaveAssets();
    }
}
