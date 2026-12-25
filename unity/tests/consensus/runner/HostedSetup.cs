// A player whose matches a PurrTransport carries, for runner.mjs with --purrnet: purrnet.dev doesn't register it either
using System;
using PurrNet;
using PurrNet.Transports;
using UnityEditor.SceneManagement;
using UnityEngine;
using Constants = PurrNet.Utils.ApplicationConstants;

public static class HostedSetup
{
    public static void Refused()
    {
        RunnerSetup.Refused();
        Constants.Set(PurrServicesProjectLink.KeyBuildApiKey, Environment.GetEnvironmentVariable("PURR_CONSENSUS_TEST_PROJECT"));
        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene);
        var network = new GameObject("NetworkManager");
        network.SetActive(false); // Nothing of it runs in the editor
        network.AddComponent<PurrTransport>();
        network.AddComponent<NetworkManager>();
        RunnerSetup.Build(scene, "Assets/Hosted.unity");
    }
}
