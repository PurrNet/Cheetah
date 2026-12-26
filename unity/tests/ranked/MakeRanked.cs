// The project ranked.mjs builds: a menu with nothing of a match in it, first in Build Settings, and two levels.
using System;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.Build.Reporting;
using UnityEditor.SceneManagement;
using UnityEngine;
using Object = UnityEngine.Object;

public static class MakeRanked
{
    public static void Player()
    {
        var cube = GameObject.CreatePrimitive(PrimitiveType.Cube);
        cube.AddComponent<Mover>();
        var body = PrefabUtility.SaveAsPrefabAsset(cube, "Assets/Cube.prefab").GetComponent<Mover>();
        Object.DestroyImmediate(cube);
        var scenes = new[] { "Menu", "Small", "Large" }.Select(name =>
        {
            var scene = EditorSceneManager.NewScene(NewSceneSetup.DefaultGameObjects, NewSceneMode.Single);
            if (name != "Menu") new GameObject("Spawner").AddComponent<Spawner>().playerPrefab = body;
            var path = $"Assets/{name}.unity";
            if (!EditorSceneManager.SaveScene(scene, path)) throw new IOException(path);
            return path;
        }).ToArray();
        EditorBuildSettings.scenes = scenes.Select(path => new EditorBuildSettingsScene(path, true)).ToArray();
        AssetDatabase.SaveAssets();
        EditorSceneManager.OpenScene(scenes[0]);
        var target = EditorUserBuildSettings.activeBuildTarget;
        var report = BuildPipeline.BuildPlayer(new BuildPlayerOptions
        {
            scenes = scenes,
            locationPathName = Environment.GetEnvironmentVariable("RANKED_PLAYER"),
            target = target,
            targetGroup = BuildPipeline.GetBuildTargetGroup(target),
        });
        if (report.summary.result != BuildResult.Succeeded) throw new BuildFailedException("Player build failed.");
    }
}
