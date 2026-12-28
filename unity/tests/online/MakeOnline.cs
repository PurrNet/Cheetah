// What getting-started.md has someone do by hand, for online.mjs: the first game's scene with the Host and Join
// sample's menu in it, and the Arena sample's scene as it is, each made into a player. A build with no project linked
// opens no Consensus rooms, so the games that play online here are Player Hosted.
using System;
using System.IO;
using System.Linq;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.Build.Reporting;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using Object = UnityEngine.Object;

public static class MakeOnline
{
    const string Samples = "Assets/Samples/PurrNet Cheetah/0.0.0/";
    const string First = "Assets/First.unity";

    public static void FirstGame()
    {
        var scene = EditorSceneManager.NewScene(NewSceneSetup.DefaultGameObjects, NewSceneMode.Single);
        var cube = GameObject.CreatePrimitive(PrimitiveType.Cube);
        cube.AddComponent<Mover>();
        var player = PrefabUtility.SaveAsPrefabAsset(cube, "Assets/Cube.prefab");
        Object.DestroyImmediate(cube);
        new GameObject("Spawner").AddComponent<Spawner>().playerPrefab = player.GetComponent<Mover>();
        var sample = EditorSceneManager.OpenScene(Samples + "Host and Join/HostAndJoin.unity", OpenSceneMode.Additive);
        var menu = Object.Instantiate(sample.GetRootGameObjects().Single(o => o.name == "Host and Join"));
        menu.name = "Host and Join";
        SceneManager.MoveGameObjectToScene(menu, scene);
        EditorSceneManager.CloseScene(sample, true);
        // The page's runner, whose start flags its reader clears: the menu decides
        var runner = new GameObject("PurrNet Cheetah").AddComponent<PurrRunner>();
        runner.startServerFlags = runner.startClientFlags = PurrStartFlags.None;
        if (!EditorSceneManager.SaveScene(scene, First)) throw new IOException(First);
        Player(First); // As the project is: the build warns that it has no project
        PlayerHosted();
        Player(First);
    }

    public static void Arena()
    {
        PlayerHosted();
        Player(Samples + "Arena/Arena.unity");
    }

    static void PlayerHosted()
    {
        Console.WriteLine("Online: Player Hosted from here");
        PurrProjectSettings.instance.Hosting = PurrHostingMode.PlayerHosted;
        PurrProjectSettings.instance.Save();
    }

    static void Player(string scene)
    {
        EditorBuildSettings.scenes = new[] { new EditorBuildSettingsScene(scene, true) };
        AssetDatabase.SaveAssets(); // The game starts in the list's first scene, which its build reads from the file
        EditorSceneManager.OpenScene(scene);
        var report = BuildPipeline.BuildPlayer(new BuildPlayerOptions
        {
            scenes = new[] { scene },
            locationPathName = Environment.GetEnvironmentVariable("ONLINE_PLAYER"),
            target = EditorUserBuildSettings.activeBuildTarget,
            targetGroup = BuildPipeline.GetBuildTargetGroup(EditorUserBuildSettings.activeBuildTarget),
        });
        if (report.summary.result != BuildResult.Succeeded) throw new BuildFailedException("Player build failed.");
    }
}
