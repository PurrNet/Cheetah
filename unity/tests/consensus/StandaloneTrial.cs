// Copied into disposable trial players only. Desktop players normally
// share the supervisor's files. Phones have separate file systems.
using System;
using System.Collections;
using System.IO;
using System.Reflection;
using System.Threading;
using PurrNet;
using PurrNet.Cheetah.Unity;
using PurrNet.Transports;
using UnityEngine;
using Session = PurrNet.Cheetah.Session;

public sealed class StandaloneTrial : MonoBehaviour
{
    string directory;
    NetworkManager manager;
    PurrRunner runner;
    int servers, joins, leaves;
    int attempts, disconnects, selfReturns, peerReturns;
    bool requested;

    [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
    static void Boot()
    {
        if (Application.isBatchMode && !Application.isEditor)
            new GameObject("Standalone trial").AddComponent<StandaloneTrial>();
    }

    static void Check(bool success, string message)
    {
        if (!success) throw new InvalidOperationException(message);
    }

    IEnumerator Start()
    {
        var test = Play();
        var end = Time.realtimeSinceStartupAsDouble + 45;
        for (;;)
        {
            try
            {
                Check(Time.realtimeSinceStartupAsDouble < end, "Player timed out");
                Check(servers == 0, "A player started a server");
                if (!test.MoveNext()) break;
            }
            catch (Exception error)
            {
                if (Directory.Exists(directory)) Signal("abort");
                Debug.LogException(error);
                Application.Quit(1);
                yield break;
            }
            if (Seen("abort"))
            {
                Application.Quit(1);
                yield break;
            }
            yield return null;
        }
        Application.Quit(0);
    }

    void Signal(string name) => File.WriteAllText(Path.Combine(directory, name), "");
#if PURR_MOBILE_TRIAL
    MobileTrial mobile;
    bool Seen(string name) => mobile.Seen(name);
#else
    bool Seen(string name) => File.Exists(Path.Combine(directory, name));
#endif

    IEnumerator Play()
    {
        Application.targetFrameRate = 120;
#if PURR_MOBILE_TRIAL
        mobile = MobileTrial.Open();
        directory = mobile.directory;
        var role = mobile.role;
        var key = mobile.key;
        var port = mobile.port;
        var room = mobile.room;
        var region = mobile.region;
        bool reconnect = true, registered = false;
#else
        directory = Environment.GetEnvironmentVariable("PURR_TRIAL_DIRECTORY");
        var role = Environment.GetEnvironmentVariable("PURR_TRIAL_ROLE");
        var key = Environment.GetEnvironmentVariable("PURR_TRIAL_KEY");
        var port = Environment.GetEnvironmentVariable("PURR_TRIAL_PORT");
        var room = Environment.GetEnvironmentVariable("PURR_TRIAL_ROOM");
        var region = Environment.GetEnvironmentVariable("PURR_TRIAL_REGION") ?? "france";
        bool reconnect = Environment.GetEnvironmentVariable("PURR_TRIAL_RECONNECT") == "1";
        bool registered = Environment.GetEnvironmentVariable("PURR_TRIAL_REGISTERED") == "1";
#endif
        Check(Directory.Exists(directory) && (role == "creator" || role == "guest"), "Use the trial supervisor");
        bool create = role == "creator";
        uint player = create ? 1u : 2u;
        bool hosted = !string.IsNullOrEmpty(key);
#if PURR_CONSENSUS_PLAYER_TRIAL
        Check(!hosted && ushort.TryParse(port, out var n) && n > 0 && reconnect, "Use only the integrated loopback trial");
        string url = "http://127.0.0.1:" + port + "/consensus/";
        key = Environment.GetEnvironmentVariable("PURR_CONSENSUS_TEST_PROJECT");
        Check(!string.IsNullOrEmpty(key), "Missing local project");
#else
        Check(hosted ? string.IsNullOrEmpty(port) : ushort.TryParse(port, out var n) && n > 0, "Invalid destination");
        string url = hosted ? "https://purrtransport.purrservers.com/" : "http://127.0.0.1:" + port + "/";
#endif
        var network = new GameObject("NetworkManager");
        network.SetActive(false);
        var relay = network.AddComponent<PurrTransport>();
        if (hosted) Check(relay.masterServer == url, "Expected the production Master Server by default");
        else relay.masterServer = url;
        relay.roomName = room;
        Check(relay.hasProjectKey == registered, "Unexpected project link");
        if (!string.IsNullOrEmpty(key))
        {
            if (registered) Check(relay.projectKey == key, "Wrong build project");
            else relay.projectKey = key;
            if (create) relay.SetServer(new RelayServer
            {
                region = region,
                host = hosted ? "purrtransport.purrservers.com" : "127.0.0.1"
            });
        }
        manager = network.AddComponent<NetworkManager>();
        manager.tickRate = 60;
        manager.startServerFlags = StartFlags.None;
        manager.startClientFlags = StartFlags.None;
        manager.SetNetworkRules(ScriptableObject.CreateInstance<NetworkRules>());
        var prefabs = ScriptableObject.CreateInstance<NetworkPrefabs>();
        prefabs.autoGenerate = false;
        manager.SetPrefabProvider(prefabs);
        manager.transport = relay;
        network.SetActive(true);
        manager.onServerConnectionState += state => servers++;
        manager.onPlayerJoined += (id, returning, server) =>
        {
            joins++;
            if (!returning) return;
            if (id == new PlayerID(player, false)) selfReturns++;
            else peerReturns++;
        };
        manager.onPlayerLeft += (id, server) => leaves++;
        manager.onClientConnectionState += state => { if (state == ConnectionState.Connecting) attempts++; };
        manager.onClientDisconnected += info => { requested = info.wasLocalRequest; disconnects++; };
        runner = new GameObject("Purr").AddComponent<PurrRunner>();
        var shape = new GameObject("Round");
        shape.transform.SetParent(network.transform);
        shape.SetActive(false);
        shape.AddComponent<Round>();
        runner.views.Add(new PurrViewRule { match = "Round", prefab = shape });
        Check(runner.network?.GetType().Name == "PurrConsensusNetwork" && runner.waiting,
            $"Consensus unavailable on {runner.network?.GetType().Name}, waiting={runner.waiting}, {runner.message}");
        Signal(role + "-ready");
        while (!Seen(create ? "guest-ready" : "join")) yield return null;
        if (create) manager.StartHost();
        else manager.StartClient();
        while (!manager.isClient)
        {
            Check(manager.clientState == ConnectionState.Connecting, "Admission failed " + runner.message);
            if (!create) Check(FindAnyObjectByType<Round>() == null, "Incomplete replay shown");
            yield return null;
        }
        uint admitted = runner.status.verifiedTick;
        uint joinTick = reconnect ? 150u : 12u;
        CheckClient(relay, player, create ? 1u : joinTick);
        Session.End();
        var round = FindAnyObjectByType<Round>();
        Check(round && round.ready == (create ? 0 : 1), "Incorrect state at admission");
        Command(round, (int)player);
        if (create)
        {
            while (runner.status.verifiedTick < joinTick || round.ready != 1) yield return null;
            Check(round.players == 1 && joins == 1, "Creator must start alone");
            Signal("join");
        }
        while (runner.status.verifiedTick < 100 || round.ready != 3 || round.players != 2) yield return null;
        Check(manager.playerCount == 2 && joins == 2 && round.jumps == 0, "Wrong shared state");
        uint shared = runner.status.verifiedTick;
        uint final;
        Signal(role + "-shared");
        if (reconnect)
        {
            var recovery = Recover(role, relay, round, player, admitted, shared);
            while (recovery.MoveNext()) yield return null;
            yield break;
        }
        if (create)
        {
            while (!Seen("guest-shared") || runner.status.verifiedTick < shared + 30) yield return null;
            final = runner.status.verifiedTick;
            Session.Leave();
        }
        else
        {
            while (runner.status.verifiedTick < 600) yield return null;
            final = runner.status.verifiedTick;
            Check(runner.status.verifiedTick == 600 && round.ticks == 600 && round.players == 1 &&
                round.ready == 3 && manager.playerCount == 1 && leaves == 1, "Guest failed to finish alone");
        }
        while (manager.clientState != ConnectionState.Disconnected) yield return null;
        Check((PurrDisconnect)runner.status.reason == (create ? PurrDisconnect.Left : PurrDisconnect.Ended) &&
            leaves == 2 && manager.playerCount == 0 && !manager.isClient && servers == 0, "Invalid disconnect");
        File.WriteAllText(Path.Combine(directory, role + ".txt"), $"{admitted} {shared} {final}");
    }

    void CheckClient(PurrTransport relay, uint player, uint minimum)
    {
        Check(manager.isLocalPlayerReady && manager.localPlayer == new PlayerID(player, false) &&
            runner.status.player == player && runner.PlayerNumber(player, out var number) && number == player &&
            runner.status.verifiedTick >= minimum, "Wrong player or start tick");
        var expected = PurrTransport.ConnectionProtocol.WebSocket;
#if PURR_MOBILE_TRIAL
        expected = mobile.CheckLink(attempts, relay.clientConnectionProtocol);
#elif PURR_CONSENSUS_PLAYER_TRIAL
        // Guest starts on UDP. Rejoining swaps the two paths so both seat
        // proofs have to survive a change of transport.
        if ((player == 2) == (attempts == 1)) expected = PurrTransport.ConnectionProtocol.UDP;
#else
        if (Environment.GetEnvironmentVariable("PURR_TRIAL_EXPECT_UDP") == "1")
            expected = PurrTransport.ConnectionProtocol.UDP;
#endif
        Check(relay.clientConnectionProtocol == expected, $"Expected {expected}, got {relay.clientConnectionProtocol}");
        Check(!manager.isHost && !manager.isServer && runner.status.server == 0 &&
            relay.clientSessionLink == PurrTransport.SessionLink.Relay, "Expected a relay client");
    }

    void Command(Round round, int points)
    {
        var target = round.GetComponent<PurrEntity>().entity.id;
        Check(runner.SendCommand("Round_Ready", target, new object[] { points }), "Command refused");
    }

    void LoseSocket()
    {
#if PURR_MOBILE_TRIAL
        if (mobile.externalDrop)
        {
            Signal("interrupt");
            return; // Only a real network interruption can complete this case.
        }
#endif
        // Interrupt only this player's active network I/O. No manager stop,
        // leave packet or changes to the game, hosting service or other processes.
        const BindingFlags flags = BindingFlags.Instance | BindingFlags.NonPublic;
        var network = runner.network;
        var socket = network.GetType().GetField("socket", flags).GetValue(network);
        var lifetime = (CancellationTokenSource)socket.GetType().GetField("lifetime", flags).GetValue(socket);
        lifetime.CancelAfter(1);
    }

    IEnumerator Recover(string role, PurrTransport relay, Round round, uint player, uint admitted, uint shared)
    {
        bool create = player == 1;
        Check(selfReturns == 0 && peerReturns == 0 && attempts == 1, "Unexpected initial return");
        if (create)
        {
            while (!Seen("guest-shared") || runner.status.verifiedTick < shared + 30) yield return null;
        }
        else
        {
            while (manager.playerCount != 1 || round.players != 1) yield return null;
            uint alone = runner.status.verifiedTick;
            while (runner.status.verifiedTick < alone + 128) yield return null;
            Check(manager.playerCount == 1 && round.players == 1 && round.ready == 3, "Guest failed to play alone");
            Signal("resume-creator");
            while (manager.playerCount != 2 || round.ready != 7 || !Seen("creator-resumed")) yield return null;
            Check(peerReturns == 1, "Guest did not see the original creator return");
        }
        uint departed = runner.status.verifiedTick;
        if (create) Session.Leave();
        else LoseSocket();
        while (manager.clientState != ConnectionState.Disconnected) yield return null;
        var reason = (PurrDisconnect)runner.status.reason;
        bool failed = reason == PurrDisconnect.Failed;
#if PURR_MOBILE_TRIAL
        failed |= mobile.externalDrop && reason == PurrDisconnect.TimedOut;
#endif
        Check(disconnects == 1 && requested == create && manager.playerCount == 0 &&
            (create ? reason == PurrDisconnect.Left : failed),
            "Expected one voluntary departure or one failed connection");
        while (!Seen("resume-" + role))
        {
            Check(manager.clientState == ConnectionState.Disconnected && attempts == 1, "Automatic reconnect");
            yield return null;
        }
        manager.StartClient();
        while (!manager.isClient)
        {
            Check(manager.clientState == ConnectionState.Connecting, "Rejoin failed " + runner.message);
            Check(FindAnyObjectByType<Round>() == null, "Incomplete replay shown on return");
            yield return null;
        }
        CheckClient(relay, player, departed + 128);
        uint returned = runner.status.verifiedTick;
        round = FindAnyObjectByType<Round>();
        Check(round && round.players == 2 && round.ready == (create ? 3 : 7) && manager.playerCount == 2 &&
            attempts == 2 && selfReturns == 1, "Incorrect state on return");
        Command(round, create ? 4 : 8);
        while (round.ready != (create ? 7 : 15) || runner.status.verifiedTick < returned + 30) yield return null;
        uint resumed = runner.status.verifiedTick;
        if (create)
        {
            Signal("creator-resumed");
            while (manager.playerCount != 1 || round.players != 1) yield return null;
            uint alone = runner.status.verifiedTick;
            while (runner.status.verifiedTick < alone + 128) yield return null;
            Check(manager.playerCount == 1 && round.players == 1 && round.ready == 7, "Creator failed to play alone");
            Signal("resume-guest");
        }
        while (runner.status.verifiedTick < 1800) yield return null;
        uint final = runner.status.verifiedTick;
        Check(final == 1800 && round.ticks == 1800 && round.ready == 15 && round.jumps == 0 &&
            round.players == 2 && manager.playerCount == 2 && selfReturns == 1 && peerReturns == 1,
            "Both players must finish together with each command applied once");
        while (manager.clientState != ConnectionState.Disconnected) yield return null;
        Check((PurrDisconnect)runner.status.reason == PurrDisconnect.Ended && attempts == 2 && disconnects == 2 &&
            joins == leaves && manager.playerCount == 0 && !manager.isClient, "Incorrect final disconnect");
        File.WriteAllText(Path.Combine(directory, role + ".txt"),
            $"{admitted} {shared} {final} {departed} {returned} {resumed}");
    }
}
