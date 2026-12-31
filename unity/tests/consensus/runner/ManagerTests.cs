// A NetworkManager's Consensus rooms (PurrTransport), in the scenes StartHost() is called from. runner.mjs runs them with
// --purrnet, beside RunnerTests and on the same relay.
using System;
using System.Collections;
using System.Reflection;
using NUnit.Framework;
using PurrNet;
using PurrNet.Cheetah.Unity;
using PurrNet.Transports;
using UnityEditor;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

public class ManagerTests
{
    GameObject network;
    NetworkManager manager;
    PurrTransport relay;
    NetworkRules rules;
    NetworkPrefabs prefabs;

    static PurrRunner Runner => PurrRunner.current;

    static void MakesRunners(bool on) =>
        typeof(PurrRunner).GetField("LaterRunners", BindingFlags.Static | BindingFlags.NonPublic).SetValue(null, on);

    IEnumerator Until(Func<bool> done, string what)
    {
        var ends = Time.realtimeSinceStartupAsDouble + 20;
        while (!done())
        {
            Assert.Less(Time.realtimeSinceStartupAsDouble, ends, $"{what}: client={manager.clientState} state={Runner?.state} tick={Runner?.status.verifiedTick} scenes={RunnerTests.Playing()} message={Runner?.message}");
            yield return null;
        }
    }

    // The manager a menu has, kept across the scenes
    void Manager(string room)
    {
        network = new GameObject("NetworkManager");
        network.SetActive(false);
        relay = network.AddComponent<PurrTransport>();
        using (var serialized = new SerializedObject(relay))
        {
            serialized.FindProperty("_masterServer").stringValue = Environment.GetEnvironmentVariable("PURR_RELAY").TrimEnd('/') + "/consensus/";
            serialized.FindProperty("_region").stringValue = "local";
            serialized.ApplyModifiedPropertiesWithoutUndo();
        }
        relay.projectKey = Environment.GetEnvironmentVariable("PURR_CONSENSUS_TEST_PROJECT");
        relay.roomName = room;
        manager = network.AddComponent<NetworkManager>();
        manager.startServerFlags = StartFlags.None;
        manager.startClientFlags = StartFlags.None;
        manager.SetNetworkRules(rules = ScriptableObject.CreateInstance<NetworkRules>());
        prefabs = ScriptableObject.CreateInstance<NetworkPrefabs>();
        prefabs.autoGenerate = false;
        manager.SetPrefabProvider(prefabs);
        manager.transport = relay;
        network.SetActive(true);
        Object.DontDestroyOnLoad(network);
    }

    [UnitySetUp]
    public IEnumerator Menu()
    {
        MakesRunners(false);
        yield return SceneManager.LoadSceneAsync("Menu");
    }

    [UnityTearDown]
    public IEnumerator End()
    {
        manager.StopClient();
        yield return null;
        if (Runner != null) Object.Destroy(Runner.gameObject);
        Object.Destroy(network);
        Object.Destroy(prefabs);
        Object.Destroy(rules);
        yield return null;
        yield return null;
    }

    // In the room, every frame it showed anything in `scene`
    IEnumerator OnlyIn(string scene)
    {
        yield return Until(() =>
        {
            var playing = RunnerTests.Playing();
            if (playing.Length > 0) Assert.AreEqual(scene, playing);
            return manager.clientState == ConnectionState.Connected && playing.Length > 0 && Runner.status.verifiedTick > 30;
        }, "in the room");
        yield return Until(() => LobbyView.region == "local" && Runner.roomRegion == "local" && LobbyView.room == Runner.room, "with its region");
        LobbyView.In(null, null);
    }

    IEnumerator Left()
    {
        manager.StopClient();
        yield return Until(() => manager.clientState == ConnectionState.Disconnected && Runner.waiting, "left");
    }

    [UnityTest]
    public IEnumerator ARoomStartsInTheSceneItWasHostedFrom()
    {
        yield return SceneManager.LoadSceneAsync("Race");
        Manager("scene");
        new GameObject("Purr").AddComponent<PurrRunner>();
        Assert.AreEqual("PurrConsensusNetwork", Runner.network?.GetType().Name);
        manager.StartHost();
        yield return OnlyIn("Race");
    }

    [UnityTest]
    public IEnumerator ARoomIsHostedWithTheLevelAMenuLoads([Values(false, true)] bool async)
    {
        Manager("menu" + async);
        MakesRunners(true);
        manager.StartHost();
        if (async) SceneManager.LoadSceneAsync("Race");
        else SceneManager.LoadScene("Race");
        yield return OnlyIn("Race");
    }

    // The runner waits for the manager's next room, whose level isn't the last one's
    [UnityTest]
    public IEnumerator TheNextRoomHasItsOwnLevel()
    {
        Manager("next");
        MakesRunners(true);
        SceneManager.LoadScene("Race");
        yield return null;
        manager.StartHost();
        yield return OnlyIn("Race");
        yield return Left();
        yield return SceneManager.LoadSceneAsync("Menu");
        relay.roomName = "after";
        manager.StartHost();
        SceneManager.LoadSceneAsync("Side");
        yield return OnlyIn("Side");
    }

    // "kept" goes on with nobody in it (runner.mjs)
    [UnityTest]
    public IEnumerator WhoeverJoinsGetsTheRoomsScene()
    {
        Manager("kept");
        MakesRunners(true);
        SceneManager.LoadScene("Race");
        yield return null;
        manager.StartHost();
        yield return OnlyIn("Race");
        yield return Left();
        yield return SceneManager.LoadSceneAsync("Menu");
        SceneManager.LoadScene("First");
        yield return null;
        manager.StartClient();
        yield return OnlyIn("Race");
        yield return Until(() => SceneManager.sceneCount == 1, "in one scene");
    }
}
