using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using PurrNet.Cheetah.Unity;
using PurrNet.Cheetah.Editor;

public static class ExpeditionSetup
{
    public static void Make()
    {
        PurrSettings.instance.command = System.Environment.GetEnvironmentVariable(PurrSettings.CommandVariable);
        PurrSettings.instance.Save();
        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        var camera = new GameObject("Main Camera").AddComponent<Camera>();
        camera.clearFlags = CameraClearFlags.SolidColor;
        camera.backgroundColor = new Color(.035f, .05f, .085f);
        var network = new GameObject("Network");
        network.AddComponent(System.Type.GetType("PurrNet.Transports.UDPTransport, PurrNet.Runtime", true));
        network.AddComponent(System.Type.GetType("LoopbackTransport, Demo.Network", true));
        new GameObject("Depths").AddComponent<Depths>();
        new GameObject("Chart").AddComponent<Chart>();
        var runner = new GameObject("Purr").AddComponent<PurrRunner>();
        runner.tickRate = 30;
        runner.arguments = "--start"; // Alone, till a player hosts or joins
        const string path = "Assets/Expedition.unity";
        if (!EditorSceneManager.SaveScene(scene, path)) throw new System.Exception("Cannot save " + path);
        EditorBuildSettings.scenes = new[] { new EditorBuildSettingsScene(path, true) };
        PlayerSettings.runInBackground = true;
        AssetDatabase.SaveAssets();
    }
}
