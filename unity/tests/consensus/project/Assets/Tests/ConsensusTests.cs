#if UNITY_EDITOR
using System;
using System.Collections;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet;
using PurrNet.Cheetah.Unity;
using PurrNet.Transports;
using UnityEditor;
using UnityEngine;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;
using Session = PurrNet.Cheetah.Session;
using Constants = PurrNet.Utils.ApplicationConstants;

public class ConsensusTests
{
    GameObject network;
    NetworkManager manager;
    PurrTransport relay;
    NetworkRules rules;
    NetworkPrefabs prefabs;
    PurrRunner runner;
    int servers, joins, leaves;
    string signals;
    uint limit;
    bool linked;
    double ExtraSeconds => limit > 600 ? limit / 60.0 : 0;

    [UnityTearDown]
    public IEnumerator TearDown()
    {
        if (linked)
        {
            Constants.Delete(PurrServicesProjectLink.KeyEditorApiKey);
            Constants.Delete(PurrServicesProjectLink.KeyEditorOverride);
            Constants.Delete(PurrServicesProjectLink.KeyBuildApiKey);
        }
        if (manager != null) manager.StopClient();
        if (runner != null) Object.Destroy(runner.gameObject);
        Object.Destroy(network);
        Object.Destroy(prefabs);
        Object.Destroy(rules);
        yield return null;
    }

    void SetUp()
    {
        network = new GameObject("NetworkManager");
        network.SetActive(false);
        relay = network.AddComponent<PurrTransport>();
        using var serialized = new SerializedObject(relay);
        var mode = serialized.FindProperty("_hostingMode");
        Assert.AreEqual("Consensus", mode.enumNames[mode.enumValueIndex]);
        string project = Environment.GetEnvironmentVariable("PURR_CONSENSUS_TEST_PROJECT");
        var local = "http://127.0.0.1:" + Environment.GetEnvironmentVariable("PURR_CONSENSUS_PORT") + "/";
        serialized.FindProperty("_masterServer").stringValue = local;
        serialized.ApplyModifiedPropertiesWithoutUndo();
        Assert.AreEqual(local, relay.masterServer);
        relay.roomName = "two-editors";
        manager = network.AddComponent<NetworkManager>();
        manager.tickRate = 60;
        manager.startServerFlags = StartFlags.None;
        manager.startClientFlags = StartFlags.None;
        manager.SetNetworkRules(rules = ScriptableObject.CreateInstance<NetworkRules>());
        prefabs = ScriptableObject.CreateInstance<NetworkPrefabs>();
        prefabs.autoGenerate = false;
        manager.SetPrefabProvider(prefabs);
        manager.transport = relay;
        network.SetActive(true);
        manager.onServerConnectionState += state => servers++;
        manager.onPlayerJoined += (id, reconnect, server) => joins++;
        manager.onPlayerLeft += (id, server) => leaves++;
        runner = new GameObject("Purr").AddComponent<PurrRunner>();
        var shape = new GameObject("Round");
        shape.transform.SetParent(network.transform);
        shape.SetActive(false);
        shape.AddComponent<Round>();
        runner.views.Add(new PurrViewRule { match = "Round", prefab = shape });
        Assert.AreEqual("PurrConsensusNetwork", runner.network?.GetType().Name);
        Assert.IsTrue(runner.waiting);
        Assert.IsFalse(relay.hasProjectKey, "The isolated test project must start without a real key");
        if (!string.IsNullOrEmpty(project)) ConfigureHosted(project, local + "consensus/");
    }

    void ConfigureHosted(string project, string local)
    {
        Assert.IsTrue(Application.isBatchMode);
        Assert.IsFalse(PurrServicesProjectLink.isBuildLinked || PurrServicesProjectLink.isEditorProfile);
        int states = 0;
        void Observe(ConnectionState state) => states++;
        manager.onClientConnectionState += Observe;
        void Refused(bool create, string reason)
        {
            LogAssert.Expect(LogType.Error, new Regex(reason));
            if (create) manager.StartHost();
            else manager.StartClient();
            Assert.AreEqual(ConnectionState.Disconnected, manager.clientState);
            Assert.AreEqual(0, states + servers);
            Assert.IsTrue(runner.waiting);
        }
        const string setup = "PurrTransport.projectKey isn't a public project key.*Tools/PurrNet/PurrServices";
        relay.masterServer = "https://balancer.invalid/";
        relay.roomName = "";
        relay.projectKey = "sk_" + new string('a', 64);
        Refused(true, setup);
        Assert.IsTrue(string.IsNullOrEmpty(relay.roomName), "No name allocated before project setup");
        relay.roomName = "two-editors";
        relay.projectKey = project + "\r\nname: bad";
        Refused(false, setup);
        relay.projectKey = project;
#pragma warning disable CS0618 // The setter is what a script without a relay list has.
        relay.region = "bad\r\nregion";
        Refused(true, "Region on PurrTransport");
        relay.region = "";
#pragma warning restore CS0618
        foreach (var bad in new[] { "http://balancer.invalid/", "https://user@balancer.invalid/",
                     "https://balancer.invalid/?token=test", "https://balancer.invalid/api/" })
        {
            relay.masterServer = bad;
            Refused(false, "Set Master Server under Advanced");
        }

        relay.masterServer = local;
        relay.projectKey = null;
        linked = true;
        Constants.Set(PurrServicesProjectLink.KeyBuildApiKey, project);
        Constants.Set(PurrServicesProjectLink.KeyEditorOverride, "true");
        Assert.IsTrue(string.IsNullOrEmpty(relay.projectKey), "An unlinked editor profile borrowed the build key");
        manager.onClientConnectionState -= Observe;

        switch (Environment.GetEnvironmentVariable("PURR_CONSENSUS_ID"))
        {
            case "1":
                Constants.Delete(PurrServicesProjectLink.KeyEditorOverride);
                relay.SetServer(new RelayServer { region = "local", host = "127.0.0.1" });
                break;
            case "2":
                Constants.Set(PurrServicesProjectLink.KeyEditorApiKey, project);
                break;
            default:
                // The runtime override wins even if a different project is linked.
                Constants.Set(PurrServicesProjectLink.KeyEditorApiKey, "pk_pub_" + new string('b', 64));
                relay.projectKey = project;
                break;
        }
        Assert.IsTrue(relay.hasProjectKey);
        // A callback changing the configured key cannot retarget an outstanding request.
        manager.onClientConnectionState += state =>
        {
            if (state == ConnectionState.Connecting) relay.projectKey = "pk_pub_" + new string('c', 64);
            if (state == ConnectionState.Connected) relay.projectKey = project;
        };
    }

    IEnumerator WaitFor(Func<bool> done)
    {
        var end = Time.realtimeSinceStartupAsDouble + 75 + ExtraSeconds;
        while (!done())
        {
            if (Time.realtimeSinceStartupAsDouble > end || manager.clientState == ConnectionState.Disconnected)
                Assert.Fail($"client {manager.clientState}, runner {runner.state}, tick {runner.status.verifiedTick}, reason {(PurrDisconnect)runner.status.reason} {runner.message}");
            yield return null;
        }
    }

    void Signal(string name) => File.WriteAllText(Path.Combine(signals, name), "");

    IEnumerator OfflineUntil(string name)
    {
        var end = Time.realtimeSinceStartupAsDouble + 60 + ExtraSeconds;
        while (!File.Exists(Path.Combine(signals, name)))
        {
            Assert.AreEqual(ConnectionState.Disconnected, manager.clientState, "No automatic reconnect");
            if (File.Exists(Path.Combine(signals, "abort"))) Assert.Fail("Other editor stopped while waiting for " + name);
            if (Time.realtimeSinceStartupAsDouble > end) Assert.Fail("Timed out waiting for " + name);
            yield return null;
        }
    }

    Round World() => Object.FindAnyObjectByType<Round>();

    void Command(int value)
    {
        var target = World().GetComponent<PurrEntity>().entity.id;
        Assert.IsTrue(runner.SendCommand("Round_Ready", target, new object[] { value }));
    }

    IEnumerator Connected(uint player, uint minimum)
    {
        var end = Time.realtimeSinceStartupAsDouble + 30;
        while (!manager.isClient)
        {
            if (Time.realtimeSinceStartupAsDouble > end)
                Assert.Fail($"Player {player} failed to connect. Runner {runner.state} {runner.message}");
            Assert.AreEqual(ConnectionState.Connecting, manager.clientState, runner.message);
            Assert.IsFalse(manager.isLocalPlayerReady);
            // The initial creator can already predict during warmup.
            if (minimum > 1) Assert.IsNull(World(), "A partially replayed world must never be shown");
            yield return null;
        }
        Assert.IsFalse(manager.isServer || manager.isHost);
        Assert.IsTrue(manager.isLocalPlayerReady);
        Assert.AreEqual(new PlayerID(player, false), manager.localPlayer);
        Assert.AreEqual(player, runner.status.player);
        Assert.IsTrue(runner.PlayerNumber(player, out var number));
        Assert.AreEqual(player, number);
        Assert.GreaterOrEqual(runner.status.verifiedTick, minimum);
        Assert.IsNotNull(World());
    }

    // Both editors start before the relay clock. Use observed applied ticks
    // to schedule the late join, creator leave and real network interruption.
    IEnumerator Recover(bool create)
    {
        RoundView.seen = RoundView.verified = 0;
        uint player = create ? 1u : 2u;
        int selfReturns = 0, peerReturns = 0;
        manager.onPlayerJoined += (id, returning, server) =>
        {
            if (!returning) return;
            if (id == manager.localPlayer) selfReturns++;
            else peerReturns++;
        };
        int disconnects = 0;
        ClientDisconnectInfo last = default;
        manager.onClientDisconnected += info => { last = info; disconnects++; };
        if (create)
        {
            yield return OfflineUntil("ready");
            manager.StartHost();
            yield return Connected(player, 1);
            Assert.AreEqual(1, manager.playerCount);
            Command(1);
            yield return WaitFor(() => runner.status.verifiedTick >= 150);
            Assert.AreEqual(1, World().ready);
            Signal("join");
        }
        else
        {
            Signal("ready");
            yield return OfflineUntil("join");
            manager.StartClient();
            yield return Connected(player, 150);
            Assert.AreEqual(0, RoundView.seen);
            Assert.AreEqual(0, RoundView.verified);
            Assert.AreEqual(1, World().ready, "Earlier commands must still affect the world");
            Command(2);
        }
        yield return WaitFor(() => runner.status.verifiedTick >= 250);
        Assert.AreEqual(3, World().ready);
        Assert.AreEqual(2, World().players);
        Assert.AreEqual(0, selfReturns + peerReturns);
        Assert.AreEqual(create ? 2 : 1, RoundView.verified);
        if (create)
        {
            Session.Leave();
            yield return WaitFor(() => manager.clientState == ConnectionState.Disconnected);
            Assert.IsTrue(last.wasLocalRequest);
            yield return OfflineUntil("resume-creator");
            manager.StartClient();
            yield return Connected(player, 365);
            Assert.AreEqual(2, RoundView.verified, "No effects from the replayed ticks");
            Assert.AreEqual(3, World().ready);
            Command(4);
            yield return WaitFor(() => manager.playerCount == 1);
            yield return WaitFor(() => runner.status.verifiedTick >= 490);
            Assert.AreEqual(7, World().ready);
            Signal("resume-joiner");
        }
        else
        {
            yield return WaitFor(() => manager.playerCount == 1);
            yield return WaitFor(() => runner.status.verifiedTick >= 365);
            Signal("resume-creator");
            yield return WaitFor(() => manager.playerCount == 2 && runner.status.verifiedTick >= 440);
            Assert.AreEqual(7, World().ready);
            Signal("drop");
            yield return WaitFor(() => manager.clientState == ConnectionState.Disconnected);
            Assert.IsFalse(last.wasLocalRequest);
            yield return OfflineUntil("resume-joiner");
            manager.StartClient();
            yield return Connected(player, 490);
            Assert.AreEqual(3, RoundView.verified);
            Assert.AreEqual(7, World().ready);
            Command(8);
        }
        yield return WaitFor(() => runner.status.verifiedTick == 600);
        Assert.AreEqual(15, World().ready, "Commands resume in sequence and apply once");
        Assert.AreEqual(600, World().ticks);
        Assert.AreEqual(2, World().players);
        Assert.AreEqual(2, manager.playerCount);
        Assert.AreEqual(1, selfReturns);
        Assert.AreEqual(1, peerReturns);
        Assert.AreEqual(4, RoundView.seen);
        Assert.AreEqual(4, RoundView.verified);
        yield return WaitFor(() => manager.clientState == ConnectionState.Disconnected);
        Assert.AreEqual(PurrDisconnect.Ended, (PurrDisconnect)runner.status.reason);
        Assert.AreEqual(2, disconnects);
        Assert.AreEqual(0, servers);
        Assert.AreEqual(joins, leaves);
    }

    IEnumerator PlayAlone()
    {
        manager.StartHost();
        yield return Connected(1, 1);
        Assert.AreEqual(1, manager.playerCount);
        Session.End();
        Command(1);
        yield return WaitFor(() => runner.status.verifiedTick == 600);
        var round = World();
        Assert.AreEqual(600, round.ticks);
        Assert.AreEqual(1, round.players);
        Assert.AreEqual(1, round.ready);
        Assert.AreEqual(5, RoundView.seen);
        Assert.AreEqual(5, RoundView.verified);
        Assert.AreEqual(0, RoundView.finishes);
        yield return WaitFor(() => manager.clientState == ConnectionState.Disconnected);
        Assert.AreEqual(PurrDisconnect.Ended, (PurrDisconnect)runner.status.reason);
        Assert.AreEqual(0, servers);
        Assert.AreEqual(1, joins);
        Assert.AreEqual(1, leaves);
    }

    void CheckRace(uint sender, int racers, int speeds)
    {
        var round = World();
        Assert.AreEqual(new PlayerID(sender, false), round.lastDriver, "The command carries its actual sender");
        Assert.AreEqual(racers, round.racers, "Leaving removes only that player's racer");
        Assert.AreEqual(speeds, round.speeds, "Every active racer keeps its own speed");
        Assert.Greater(round.distance, 0, "Racers moved on the restored course");
    }

    // Let two players establish a checkpoint. In the race also drop the third
    // player's socket while the creator is out. Player 2 keeps driving alone.
    IEnumerator PlayFromSnapshot(uint player, bool game)
    {
        uint third = game ? 750u : 450u;
        uint fourth = limit - (game ? 900u : 360u);
        uint resume = limit - (game ? 450u : 270u);
        int returns = 0, thirdReturns = 0;
        manager.onPlayerJoined += (id, returning, server) =>
        {
            if (!returning) return;
            if (game && id == new PlayerID(3, false))
            {
                thirdReturns++;
                return;
            }
            Assert.AreEqual(new PlayerID(1, false), id);
            returns++;
        };
        if (player == 1)
        {
            for (int i = 2; i <= 4; i++) yield return OfflineUntil("ready-" + i);
            manager.StartHost();
            yield return Connected(1, 1);
            Command(game ? -1 : 1);
            yield return WaitFor(() => runner.status.verifiedTick >= 20 && World().ready == 1);
            Signal("join-2");
            yield return WaitFor(() => runner.status.verifiedTick >= (game ? 900 : 540) &&
                manager.playerCount == 3 && World().ready == 7 && (!game || World().racers == 3));
            if (game) CheckRace(3, 3, 7);
            Session.Leave();
            yield return WaitFor(() => manager.clientState == ConnectionState.Disconnected);
            yield return OfflineUntil("join-1");
            int seen = RoundView.seen, verified = RoundView.verified;
            if (game) Assert.AreEqual(3, verified, "The creator saw the first three starts");
            manager.StartClient();
            yield return Connected(1, fourth);
            Assert.AreEqual(seen, RoundView.seen);
            Assert.AreEqual(verified, RoundView.verified);
            Assert.AreEqual(game ? 47 : 15, World().ready);
            if (game) CheckRace(4, 3, 42);
            Command(16);
        }
        else
        {
            Signal("ready-" + player);
            yield return OfflineUntil("join-" + player);
            manager.StartClient();
            yield return Connected(player, player == 2 ? 20u : player == 3 ? third : fourth);
            Assert.AreEqual(player == 2 ? 1 : player == 3 ? 3 : game ? 39 : 7, World().ready);
            Assert.AreEqual(0, RoundView.seen);
            Assert.AreEqual(0, RoundView.verified);
            if (game)
            {
                if (player == 2) CheckRace(1, 1, 1);
                if (player == 3) CheckRace(2, 2, 3);
                if (player == 4) CheckRace(3, 2, 34);
            }
            Command(1 << (int)(player - 1));
            if (player == 2)
            {
                yield return WaitFor(() => runner.status.verifiedTick >= third && World().ready == 3);
                Signal("join-3");
                if (game)
                {
                    // A leave removes its owned entity at the end of the tick.
                    // Let the leaderboard observe the new roster before the next cut.
                    yield return WaitFor(() => runner.status.verifiedTick >= 1080 && manager.playerCount == 2 &&
                        !manager.players.Contains(new PlayerID(1, false)) && World().ready == 7 && World().racers == 2);
                    CheckRace(3, 2, 6);
                    Signal("drop-3");
                    yield return WaitFor(() => runner.status.verifiedTick >= 1170 && manager.playerCount == 1 &&
                        World().racers == 1);
                    Assert.AreEqual(2, World().speeds);
                    Signal("rejoin-3");
                }
                yield return WaitFor(() => runner.status.verifiedTick >= fourth &&
                    manager.playerCount == 2 && World().ready == (game ? 39 : 7));
                Signal("join-4");
            }
            if (game && player == 3)
            {
                int drops = 0;
                manager.onClientDisconnected += info => { if (!info.wasLocalRequest) drops++; };
                yield return WaitFor(() => manager.clientState == ConnectionState.Disconnected);
                Assert.AreEqual(1, drops, "The relay connection must drop without a local leave");
                int seen = RoundView.seen, verified = RoundView.verified;
                Assert.AreEqual(1, verified, "Only the third racer's own start was live");
                yield return OfflineUntil("rejoin-3");
                manager.StartClient();
                yield return Connected(3, 1170);
                Assert.AreEqual(seen, RoundView.seen);
                Assert.AreEqual(verified, RoundView.verified);
                Assert.AreEqual(7, World().ready);
                CheckRace(3, 1, 2);
                Command(32);
            }
            if (player == 4)
            {
                Assert.AreEqual(3, manager.playerCount);
                Assert.IsFalse(manager.players.Contains(new PlayerID(1, false)));
                yield return WaitFor(() => runner.status.verifiedTick >= resume && World().ready == (game ? 47 : 15));
                Signal("join-1");
            }
        }
        yield return WaitFor(() => runner.status.verifiedTick == limit);
        Assert.AreEqual(limit, World().ticks);
        Assert.AreEqual(game ? 63 : 31, World().ready);
        Assert.AreEqual(4, World().players);
        Assert.AreEqual(4, manager.playerCount);
        Assert.AreEqual(1, returns);
        Assert.AreEqual(game && (player == 2 || player == 3) ? 1 : 0, thirdReturns);
        if (game)
        {
            CheckRace(1, 4, 58);
            Assert.Greater(World().distance, 2 * (int)limit);
            int liveStarts = player == 2 ? 5 : player == 4 ? 2 : 4;
            Assert.GreaterOrEqual(RoundView.seen, liveStarts, "Live commands must produce local effects");
            Assert.AreEqual(liveStarts, RoundView.verified,
                "Only commands while this player was present release their verified effects");
        }
        for (uint id = 1; id <= 4; id++)
        {
            Assert.IsTrue(manager.players.Contains(new PlayerID(id, false)));
            Assert.IsTrue(runner.PlayerNumber(id, out var number));
            Assert.AreEqual(id, number);
        }
        yield return WaitFor(() => manager.clientState == ConnectionState.Disconnected);
        Assert.AreEqual(PurrDisconnect.Ended, (PurrDisconnect)runner.status.reason);
        Assert.AreEqual(0, servers);
        Assert.AreEqual(joins, leaves);
    }

    [UnityTest, Timeout(3900000)]
    public IEnumerator BothAreClients()
    {
        SetUp();
        RoundView.finishes = RoundView.seen = RoundView.verified = 0;
        var scenario = Environment.GetEnvironmentVariable("PURR_CONSENSUS_CASE");
        limit = uint.Parse(Environment.GetEnvironmentVariable("PURR_CONSENSUS_TICKS"));
        bool early = scenario == "finish";
        var ping = relay.Ping();
        Assert.IsTrue(ping.IsCompleted && !ping.Result.success);
        StringAssert.Contains("consensus", ping.Result.error);
        Assert.IsTrue(relay.GetHostMigrationStateAsync().Exception?.InnerException is InvalidOperationException);
        bool create = Environment.GetEnvironmentVariable("PURR_CONSENSUS_ROLE") == "creator";
        signals = Environment.GetEnvironmentVariable("PURR_CONSENSUS_SIGNALS");
        if (scenario == "snapshot" || scenario == "game")
        {
            yield return PlayFromSnapshot(uint.Parse(Environment.GetEnvironmentVariable("PURR_CONSENSUS_ID")), scenario == "game");
            yield break;
        }
        if (scenario == "solo")
        {
            yield return PlayAlone();
            yield break;
        }
        if (scenario == "recovery")
        {
            yield return Recover(create);
            yield break;
        }
        int disconnects = 0;
        ClientDisconnectInfo last = default;
        manager.onClientDisconnected += info => { last = info; disconnects++; };
        if (create)
        {
            yield return OfflineUntil("ready");
            manager.StartHost();
            relay.enabled = false;
            Assert.AreEqual(ConnectionState.Disconnected, manager.clientState);
            Assert.AreEqual(1, disconnects);
            Assert.IsTrue(last.wasLocalRequest);
            relay.enabled = true;
            manager.StartHost();
            if (!early)
            {
                // The relay has already reserved this slot, but the reply
                // reaches the socket only after we start closing it.
                yield return WaitFor(() => File.Exists(Path.Combine(signals, "admitted")));
                Assert.AreEqual(ConnectionState.Connecting, manager.clientState);
                manager.StopClient();
                Assert.AreEqual(ConnectionState.Disconnected, manager.clientState);
                Assert.AreEqual(2, disconnects);
                Assert.IsTrue(last.wasLocalRequest);
                manager.StartClient();
            }
        }
        else
        {
            Signal("ready");
            yield return OfflineUntil("join");
            // Retry immediately, before the runner has torn down the old game.
            void Retry(ConnectionState state)
            {
                if (state != ConnectionState.Disconnected) return;
                manager.onClientConnectionState -= Retry;
                relay.roomName = "two-editors";
                manager.StartClient();
            }
            manager.onClientConnectionState += Retry;
            relay.roomName = "missing";
            manager.StartClient();
        }
        Assert.AreEqual(ConnectionState.Connecting, manager.clientState);
        uint player = create ? 1u : 2u;
        yield return Connected(player, create ? 1u : 12u);
        Assert.AreEqual(PurrTransport.ConnectionProtocol.WebSocket, relay.clientConnectionProtocol);
        Assert.AreEqual(PurrTransport.SessionLink.Relay, relay.clientSessionLink);
        Assert.AreEqual(0, runner.status.server);
        Session.End();
        var round = World();
        int firstCommand = early ? 2 : 1;
        if (create)
        {
            Assert.AreEqual(1, manager.playerCount);
            Assert.AreEqual(1, joins);
            Command(firstCommand);
            yield return WaitFor(() => runner.status.verifiedTick >= 12 && round.ready == firstCommand);
            Assert.AreEqual(1, round.players);
            Signal("join");
            yield return WaitFor(() => manager.playerCount == 2);
        }
        else
        {
            Assert.AreEqual(firstCommand, round.ready);
            Command(2);
        }
        Assert.AreEqual(2, manager.players.Count);
        Assert.AreEqual(2, manager.playerCount);
        Assert.AreEqual(2, joins);
        int previousDisconnects = create && !early ? 2 : 1;
        Assert.AreEqual(previousDisconnects, disconnects);
        Assert.AreEqual(create, last.wasLocalRequest);
        if (!create) Assert.AreEqual(DisconnectReason.ConnectionFailed, last.reason);
        for (uint slot = 1; slot <= 2; ++slot)
        {
            Assert.IsTrue(runner.PlayerNumber(slot, out var number));
            Assert.AreEqual(slot, number);
        }
        yield return WaitFor(() => runner.status.verifiedTick >= 100);
        Assert.AreEqual(early ? 4 : 3, round.ready, "Both commands reached the shared world");
        Assert.AreEqual(0, round.jumps);
        Assert.GreaterOrEqual(round.ticks, 100);
        if (early)
        {
            yield return WaitFor(() => runner.status.verifiedTick == 180);
            Assert.AreEqual(180, round.ticks);
            Assert.AreEqual(2, round.players);
        }
        else if (create)
        {
            Session.Leave();
        }
        else
        {
            yield return WaitFor(() => manager.players.Count == 1);
            Assert.AreEqual(1, leaves);
            Assert.AreEqual(manager.localPlayer, manager.players[0]);
            yield return WaitFor(() => runner.status.verifiedTick == 600);
            Assert.AreEqual(600, round.ticks);
            Assert.AreEqual(1, round.players);
        }
        yield return WaitFor(() => manager.clientState == ConnectionState.Disconnected);
        Assert.AreEqual(early ? 1 : 0, RoundView.finishes);
        Assert.AreEqual(create && !early ? PurrDisconnect.Left : PurrDisconnect.Ended, (PurrDisconnect)runner.status.reason);
        Assert.AreEqual(0, servers);
        Assert.AreEqual(previousDisconnects + 1, disconnects);
        Assert.AreEqual(create && !early, last.wasLocalRequest);
        Assert.AreEqual(0, manager.playerCount);
        Assert.AreEqual(2, leaves);
        Assert.IsFalse(manager.isLocalPlayerReady || manager.isClient || manager.isHost || manager.isServer);
    }
}
#endif
