using System;
using System.Collections;
using NUnit.Framework;
using PurrNet;
using PurrNet.Cheetah.Unity;
using PurrNet.Transports;
using UnityEditor;
using UnityEngine;
using UnityEngine.TestTools;

// Copied into the restart trial's project only. One Editor presses Play and
// hosts a room under a saved Room Name, stops, and does the same again at once.
public class EditorRestart
{
    // Set by each Host. Pressing Play reloads the scripts, which empties them.
    static NetworkManager manager;
    static PurrRunner runner;
    static double end;
    static int returns;

    static void Host()
    {
        string port = Environment.GetEnvironmentVariable("PURR_CONSENSUS_PORT");
        string key = Environment.GetEnvironmentVariable("PURR_CONSENSUS_TEST_PROJECT");
        string room = Environment.GetEnvironmentVariable("PURR_CONSENSUS_ROOM");
        Assert.IsTrue(Application.isPlaying && Application.isBatchMode && !string.IsNullOrEmpty(key) &&
            !string.IsNullOrEmpty(room), "Use the restart trial's supervisor");
        var network = new GameObject("NetworkManager");
        network.SetActive(false);
        var relay = network.AddComponent<PurrTransport>();
        relay.masterServer = "http://127.0.0.1:" + port + "/consensus/";
        // A name of the developer's own, as a scene saved before Local Discovery has.
        relay.roomName = room;
        Assert.IsFalse(relay.localDiscovery, "A Room Name turns Local Discovery off");
        relay.projectKey = key;
        relay.SetServer(new RelayServer { region = "france", host = "127.0.0.1" });
        manager = network.AddComponent<NetworkManager>();
        manager.tickRate = 30;
        manager.startServerFlags = StartFlags.None;
        manager.startClientFlags = StartFlags.None;
        manager.SetNetworkRules(ScriptableObject.CreateInstance<NetworkRules>());
        var prefabs = ScriptableObject.CreateInstance<NetworkPrefabs>();
        prefabs.autoGenerate = false;
        manager.SetPrefabProvider(prefabs);
        manager.transport = relay;
        network.SetActive(true);
        returns = 0;
        manager.onPlayerJoined += (id, returning, server) => { if (returning) returns++; };
        runner = new GameObject("Purr").AddComponent<PurrRunner>();
        var shape = new GameObject("Round");
        shape.transform.SetParent(network.transform);
        shape.SetActive(false);
        shape.AddComponent<Round>();
        runner.views.Add(new PurrViewRule { match = "Round", prefab = shape });
        Assert.AreEqual("PurrConsensusNetwork", runner.network?.GetType().Name);
        manager.StartHost();
        end = EditorApplication.timeSinceStartup + 20;
    }

    static bool Admitted()
    {
        if (manager.isClient) return true;
        Assert.AreEqual(ConnectionState.Connecting, manager.clientState, "The room was refused. " + runner.message);
        Assert.Less(EditorApplication.timeSinceStartup, end, "No room in twenty seconds. " + runner.message);
        return false;
    }

    static bool Reached(uint tick)
    {
        Assert.IsTrue(manager.isClient, "The match stopped. " + runner.message);
        Assert.Less(EditorApplication.timeSinceStartup, end, "The match stood still. " + runner.message);
        return runner.status.verifiedTick >= tick;
    }

    // Nothing but frames and the two mode changes is yielded: the test
    // continues after each reload from where it stood, without its locals.
    [UnityTest]
    public IEnumerator StopThenPlayCreatesTheSameRoomAgain()
    {
        yield return new EnterPlayMode();
        Host();
        while (!Admitted()) yield return null;
        while (!Reached(90)) yield return null;
        // Stop. The runner leaves on purpose, and the relay closes the room.
        yield return new ExitPlayMode();
        // Play again straight away, while the room's name is still held.
        yield return new EnterPlayMode();
        Host();
        while (!Admitted()) yield return null;
        Assert.AreEqual(0, returns, "A new room, and nobody returning to the one that was left");
        while (!Reached(30)) yield return null;
        yield return new ExitPlayMode();
    }
}
