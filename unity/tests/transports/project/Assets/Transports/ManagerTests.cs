// One match between two Unity editors on PurrNet's own connection: each has a NetworkManager with PurrNet's UDP
// Transport on the loopback address, one starts it as a host and the other as a client, and nothing else is asked
// of the match (PurrManagerNetwork). The server's match takes the client as PurrNet lets
// its player in, a command of the client's reaches the server's world, the ticks the client verified hash as the
// server's, and the client's PurrNet connection ending is its player leaving. Started together by
// unity/tests/transports.mjs (--only manager), with TwoEditorsTests.cs's environment and files.

using System;
using System.Collections;
using System.Globalization;
using System.Net;
using System.Reflection;
using Identities;
using LiteNetLib;
using NUnit.Framework;
using PurrNet;
using PurrNet.Cheetah.Unity;
using PurrNet.Transports;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using ConnectionState = PurrNet.Transports.ConnectionState; // LiteNetLib has one of its own
using Object = UnityEngine.Object;

namespace MatchTransportTests
{
    // PurrNet's UDP Transport as a NetworkManager starts it, with its sockets bound to the loopback address and
    // nothing else: UDPTransport binds every interface of the machine and has no setting for it, so this starts the
    // transport's two LiteNetLib managers itself, as LoopbackMatchTransport does for a transport with no manager.
    public class LoopbackUdp : UDPTransport
    {
        const BindingFlags Any = BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public;

        T Field<T>(string name)
        {
            var field = typeof(UDPTransport).GetField(name, Any);
            if (field == null) throw new MissingFieldException($"PurrNet's UDPTransport has no field {name} in this version: LoopbackUdp binds its sockets through it");
            return (T)field.GetValue(this);
        }

        void State(string name, ConnectionState state, bool asServer)
        {
            var property = typeof(UDPTransport).GetProperty(name, Any);
            var trigger = typeof(UDPTransport).GetMethod("TriggerConnectionStateEvent", Any);
            if (property == null || trigger == null) throw new MissingMemberException($"PurrNet's UDPTransport has no {name} to set, or no TriggerConnectionStateEvent, in this version");
            property.SetValue(this, state);
            trigger.Invoke(this, new object[] { asServer });
        }

        // Seconds its server, and then its client, say Connecting before they start, as a transport that reaches a
        // relay first does (PurrNet's Purr Transport): the inspector's "Starting Server" and "Starting Client"
        public float startsAfter;

        IEnumerator Later(Action start)
        {
            yield return new WaitForSecondsRealtime(startsAfter);
            start();
        }

        // As UDPTransport.Listen, on one address
        protected override void StartServerInternal()
        {
            if (startsAfter > 0 && listenerState == ConnectionState.Disconnected)
            {
                State("listenerState", ConnectionState.Connecting, true);
                StartCoroutine(Later(Listens));
                return;
            }
            Listens();
        }

        void Listens()
        {
            var server = Field<NetManager>("_server");
            var threaded = Field<bool>("_threadedSockets");
            server.IPv6Enabled = false;
            State("listenerState", ConnectionState.Connecting, true);
            var started = threaded ? server.Start(IPAddress.Loopback, IPAddress.IPv6Loopback, serverPort)
                                   : server.StartInManualMode(IPAddress.Loopback, IPAddress.IPv6Loopback, serverPort);
            if (started)
            {
                State("listenerState", ConnectionState.Connected, true);
            }
            else
            {
                State("listenerState", ConnectionState.Disconnecting, true);
                State("listenerState", ConnectionState.Disconnected, true);
            }
        }

        // The client's socket, bound before UDPTransport.Connect would bind it to every interface: a manager that
        // runs isn't started again, so the transport's own Start(0) is nothing and its Connect goes on
        protected override void StartClientInternal()
        {
            if (startsAfter > 0 && clientState == ConnectionState.Disconnected)
            {
                State("clientState", ConnectionState.Connecting, false);
                StartCoroutine(Later(Connects));
                return;
            }
            Connects();
        }

        void Connects()
        {
            var client = Field<NetManager>("_client");
            var threaded = Field<bool>("_threadedSockets");
            client.IPv6Enabled = false;
            if (!client.IsRunning)
            {
                client.ManualLogic = threaded;
                var started = threaded ? client.Start(IPAddress.Loopback, IPAddress.IPv6Loopback, 0)
                                       : client.StartInManualMode(IPAddress.Loopback, IPAddress.IPv6Loopback, 0);
                if (!started) throw new InvalidOperationException("LiteNetLib couldn't bind a socket on 127.0.0.1 for the client");
            }
            base.StartClientInternal();
        }
    }

    // Runs just after the runner's frame, before the NetworkManager's Update
    [DefaultExecutionOrder(-9999)]
    public class AfterRunner : MonoBehaviour
    {
        public Action ran;
        void Update() => ran();
    }

    public abstract class ManagerFixture : MatchFixture
    {
        protected NetworkManager manager;
        protected LoopbackUdp loopback;
        protected PurrManagerNetwork riding;

        // A NetworkManager as a project's scene has one, with nothing started: a GameObject with PurrNet's UDP
        // Transport and the manager, its rules and prefabs PurrNet's own defaults
        protected void Manager(ushort port, bool kept = false)
        {
            var network = Make("NetworkManager");
            network.SetActive(false);
            if (kept) Object.DontDestroyOnLoad(network); // As PurrNet's own Don't Destroy On Load keeps it
            loopback = network.AddComponent<LoopbackUdp>();
            loopback.address = "127.0.0.1";
            loopback.serverPort = port;
            manager = network.AddComponent<NetworkManager>();
            manager.tickRate = 60; // The match's too. PurrNet's own is 20
            manager.startServerFlags = StartFlags.None;
            manager.startClientFlags = StartFlags.None;
            manager.SetNetworkRules(ScriptableObject.CreateInstance<NetworkRules>());
            var prefabs = ScriptableObject.CreateInstance<NetworkPrefabs>();
            prefabs.autoGenerate = false;
            manager.SetPrefabProvider(prefabs);
            manager.transport = loopback;
            network.SetActive(true);
        }

        [UnityTearDown]
        public IEnumerator Stopped()
        {
            if (manager != null)
            {
                if (manager.isClient) manager.StopClient();
                if (manager.isServer) manager.StopServer();
                // PurrNet hands out what it still holds as it stops (a player that joined in this frame), which starts
                // coroutines on the manager: not on one already destroyed, where Unity says an error
                yield return null;
                if (manager != null) Object.Destroy(manager.gameObject);
            }
            manager = null;
            loopback = null;
            riding = null;
            yield return null;
        }

        protected Scene arena;

        // The scene with a NetworkManager in it, as a PurrNet project's is, and a runner as Play makes one for a
        // scene of simulated classes. Nothing of PurrNet is started, and so no game is: the runner waits.
        protected IEnumerator Opened(ushort port)
        {
            Seen.Reset();
            yield return SceneManager.LoadSceneAsync(Arena, LoadSceneMode.Single);
            arena = SceneManager.GetSceneByPath(Arena);
            launcher = GameObject.Find("Launcher");
            Assert.IsNotNull(launcher, "the Arena scene has a Launcher");
            Manager(port);
            Assert.AreEqual(arena, manager.gameObject.scene, "the NetworkManager is in the game's scene, and nothing keeps it across scenes");
            var purr = new GameObject("Purr");
            runner = purr.AddComponent<PurrRunner>();
            runner.keepSeconds = 300;
            Assert.IsInstanceOf<PurrManagerNetwork>(runner.network, "a runner in a project with a NetworkManager has its matches on the manager's connection");
            riding = (PurrManagerNetwork)runner.network;
            Assert.AreSame(manager, riding.Manager);
            for (var i = 0; i < 10; i++) yield return null;
            Assert.IsTrue(runner.waiting, "no game runs before PurrNet is a server or a client");
            Assert.IsFalse(runner.running);
            Assert.IsFalse(Shown(launcher), "the scene's objects show no entity yet");
            runner.StartCoroutine(Counting());
        }

        // The game began: on PurrNet's connection, in the scene that was open, which is the one the manager is in
        protected void Rides()
        {
            Assert.IsFalse(runner.waiting);
            runner.NetworkState(out var asked);
            Assert.AreEqual(1u, asked.supplied, "Unity carries the game's matches");
            Assert.AreEqual(1015u, asked.datagram, "what PurrNet's UDP carries in one piece, less what a broadcast puts around a datagram");
            Assert.IsTrue(manager != null, "the NetworkManager is there still");
            Assert.AreEqual(1, Instances(), "one instance of the scene, the one that was open");
            Assert.IsTrue(arena.IsValid() && arena.isLoaded, "the scene that was open is the match's: none was loaded in its place");
            Assert.AreEqual(arena, launcher.scene);
        }

        // What the carrier counted, every two seconds: a test that waits in vain says where the datagrams stopped
        protected IEnumerator Counting()
        {
            while (riding != null && runner != null)
            {
                Debug.Log($"[riding] {riding.Doing} up {riding.Up} sent {riding.Sent} received {riding.Received} dropped {riding.Dropped} state {runner.state} server {manager.serverState} client {manager.clientState} players {manager.players.Count}");
                yield return new WaitForSecondsRealtime(2);
            }
        }
    }

    // A host whose transport takes a while to start (a relay to reach), as PurrNet's inspector shows "Starting Server"
    // and "Starting Client": no game runs on the machine until PurrNet's server is up and its own client is let in
    [Category("OneEditor")]
    public class ManagerSlowStartTests : ManagerFixture
    {
        [UnityTest, Timeout(300000)]
        public IEnumerator NoGameRunsWhilePurrNetStarts()
        {
            yield return Opened(5733);
            loopback.startsAfter = 2;
            manager.tickRate = 40; // Until PurrNet starts
            // A Rigidbody of Unity's own in the air, to measure what Unity's physics does with one through the wait
            var falls = Make("Falls");
            falls.transform.position = new Vector3(40, 30, 40);
            falls.AddComponent<Rigidbody>();

            var began = Time.realtimeSinceStartup;
            manager.StartHost();
            int starting = 0, ranStarting = 0, shownStarting = 0;
            uint ticksStarting = 0;
            var states = "";
            while (!(runner.running && runner.status.open != 0) && Time.realtimeSinceStartup - began < 60)
            {
                var ready = manager.serverState == ConnectionState.Connected && manager.isLocalPlayerReady;
                if (!ready)
                {
                    starting++;
                    if (runner.running) ranStarting++;
                    if (Shown(launcher)) shownStarting++;
                    ticksStarting = Math.Max(ticksStarting, runner.status.predictedTick);
                }
                var now = $"server {manager.serverState} client {manager.clientState} own {manager.isLocalPlayerReady} waiting {runner.waiting} running {runner.running}";
                if (!states.EndsWith(now + "\n")) states += $"  {Time.realtimeSinceStartup - began:0.00}s {now}\n";
                yield return null;
            }
            var waited = Time.realtimeSinceStartup - began;
            Debug.Log($"[measured] a host on a transport that starts after {loopback.startsAfter} s, Unity {Application.unityVersion}: the game began {waited:0.00} s after StartHost; " +
                      $"of the {starting} frames before PurrNet's server was up and its own client let in, the game ran in {ranStarting}, the scene's Launcher showed an entity in {shownStarting}, " +
                      $"and the match's furthest tick was {ticksStarting}. A Rigidbody of Unity's own went from y 30 to y {falls.transform.position.y:0.00} meanwhile " +
                      $"(Physics.simulationMode is {Physics.simulationMode} now that the game runs).\n{states}");
            Assert.IsTrue(runner.running, "the game began once PurrNet's server was up and its client let in");
            Assert.Greater(starting, 10, "PurrNet was starting for a while");
            Assert.AreEqual(0, ranStarting, "no game ran while PurrNet was starting");
            Assert.AreEqual(0, shownStarting, "...and no object showed an entity");
            Assert.AreEqual(0u, ticksStarting, "...and no tick of a match was simulated");
            Assert.GreaterOrEqual(waited, loopback.startsAfter);

            // One rate: the match runs at the NetworkManager's
            Assert.AreEqual(40, runner.tickRate);
            Assert.IsTrue(runner.Pause());
            Assert.AreEqual(40u, runner.travel.tickRate, "ticks a second of the match itself");
            Assert.IsTrue(runner.Resume());
        }

        // The runner's own rate, set over the NetworkManager's: the match runs at it, and PurrNet stays at its own
        [UnityTest, Timeout(300000)]
        public IEnumerator ARunnersRateGoesOverTheManagers()
        {
            yield return Opened(5734);
            manager.tickRate = 40;
            runner.tickRate = 50;
            manager.StartHost();
            yield return Until(() => runner.running && runner.status.open != 0, 60, "the game to start as PurrNet's server started");
            Assert.AreEqual(50, runner.tickRate);
            Assert.AreEqual(40, manager.tickRate, "PurrNet's own rate is left alone");
            Assert.AreEqual(40, manager.tickModule.tickRate, "...and PurrNet ticks at it");
            Assert.IsTrue(runner.Pause());
            Assert.AreEqual(50u, runner.travel.tickRate, "ticks a second of the match itself");
            Assert.IsTrue(runner.Resume());
        }
    }

    [Category("ManagerHost")]
    public class ManagerHostTests : ManagerFixture
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator TheServersMatchTakesPurrNetsPlayers()
        {
            var role = Role.Read("host");
            yield return Opened(role.port);

            manager.StartHost();
            yield return Until(() => runner.running && runner.status.open != 0 && runner.room.Length > 0, 30, "the game to start, its match taking players, as PurrNet's server started");
            yield return Until(() => Shown(launcher), 60, "the match to show the scene's Launcher");
            Rides();
            yield return Until(() => Seen.spinnerLocalSpawned > 0 && Seen.spinnerVerifiedSpawned > 0 && Seen.spinnerLocalShown > 0, 15,
                "the PurrNet host's start-scene Spinner to hear local Spawned, verified Spawned and Shown");
            Assert.AreEqual(1, Seen.spinnerLocalSpawned, "PurrNet host heard [On<Events.Spawned>, Local] on start-scene Spinner");
            Assert.AreEqual(1, Seen.spinnerVerifiedSpawned, "PurrNet host heard [On<Events.Spawned>, Local, Verified] on start-scene Spinner");
            Assert.AreEqual(1, Seen.spinnerLocalShown, "PurrNet host heard [On<Events.Shown>, Local] on start-scene Spinner");
            Assert.AreEqual(PurrManagerNetwork.Place, runner.room);
            Assert.AreEqual(PurrNetworkAsk.Host, riding.Doing);
            Assert.AreEqual($"127.0.0.1:{role.port}", LoopbackMatchTransport.Bound(loopback, true), "PurrNet's server listens on the loopback address and nowhere else");
            role.Write($"room {role.port}");

            // PurrNet's own client on this machine is no second player of the match: the server's player is its host
            yield return Until(() => manager.isClient && !manager.localPlayer.isServer, 30, "PurrNet's client on the host to have its player");
            yield return Until(() => Said("roster 2 joined 0 left"), Role.Patience, "the other editor's player to join the match");
            Assert.IsFalse(Said("roster 3 joined"), "two players: the host and the other editor's");
            role.Write("joined");

            var gun = launcher.GetComponent<Launcher>();
            yield return Until(() => gun.fired >= 1, 120, "the client's Fire command to reach the server's world");
            role.Write($"fired {gun.fired}");

            // Its PurrNet connection ends, which the match sees as its player leaving
            yield return Until(() => Said("roster 2 joined 1 left"), Role.Patience, "the client's PurrNet connection ending to be seen in the match as its player leaving");
            role.Write("left");
            Assert.AreEqual(1, runner.status.server);
            Assert.AreEqual(PurrSessionState.Connected, runner.state, "the match goes on without it");
            // ...and connects again in the same Play: a third joining of the same match
            yield return Until(() => Said("roster 3 joined 1 left") && role.Peer("back") != null, Role.Patience, "the client to connect again and be in the match again");

            // The ticks the client verified, by their worlds' hashes
            yield return Until(() => role.Peer("hashed") != null, 30, "the client's file to have the hashes of its verified ticks");
            var theirs = role.PeerHashes();
            Assert.GreaterOrEqual(theirs.Count, 20, "the client hashed its last verified ticks");
            Assert.IsTrue(runner.Pause(), "time travel pauses the match to show its kept ticks");
            var same = 0;
            foreach (var pair in theirs)
            {
                Assert.IsTrue(runner.ShowTick(pair.Key), $"this machine kept tick {pair.Key} (it has {runner.travel.first} to {runner.travel.last})");
                Assert.AreEqual(pair.Value.ToString("x16"), runner.travel.hash.ToString("x16"), $"the client's world after tick {pair.Key} hashes as the server's");
                Assert.AreNotEqual(0ul, runner.travel.hash);
                same++;
            }
            Assert.IsTrue(runner.Resume());
            var counted = role.Peer("counted");
            Assert.IsNotNull(counted, "the client's file says what it counted");
            Debug.Log($"[measured] a match of two editors on PurrNet's connection (a NetworkManager each, UDP on 127.0.0.1), Unity {Application.unityVersion}: {same} verified ticks hash the same on both; " +
                      $"the host sent {riding.Sent} datagrams and received {riding.Received}; the client's ping {Role.Number(counted, "ping")} ms, its resyncs {Role.Number(counted, "resyncs")}");
            Assert.AreEqual(0, riding.Dropped, "nothing was dropped: every datagram was a session's, from a player of the match");

            // PurrNet's server stops under the match: it ends here, saying why
            manager.StopClient();
            manager.StopServer();
            yield return Until(() => Said("gone Failed: PurrNet's server stopped"), 15, "the match to end as PurrNet's server stopped");
            // The game ends with the network it started on, and the runner waits for the next
            yield return Until(() => runner.waiting && !runner.running, 15, "the game to end once PurrNet's server stopped");
            Assert.IsFalse(Shown(launcher), "the scene's objects show no entity with no game");
            Assert.IsTrue(manager != null && arena.isLoaded, "the scene and the manager in it are there after the game");
            role.Write("done");
        }
    }

    [Category("ManagerClient")]
    public class ManagerClientTests : ManagerFixture
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator AClientIsInItsServersMatch()
        {
            var role = Role.Read("client");
            yield return Opened(5000);

            string room = null;
            yield return Until(() => (room = role.Peer("room")) != null, Role.Patience, "the host's editor to start PurrNet's server and say its port");
            loopback.serverPort = ushort.Parse(room, CultureInfo.InvariantCulture);
            manager.StartClient();
            // Nothing else: the match is joined as PurrNet lets this machine's player in
            yield return Until(() => runner.running && runner.state == PurrSessionState.Connected && runner.status.server == 0 && runner.status.player != 0, 60, "the game to start in the server's match once PurrNet connected");
            StringAssert.StartsWith("127.0.0.1:", LoopbackMatchTransport.Bound(loopback, false), "its socket is on the loopback address and nowhere else");
            Assert.AreEqual(PurrNetworkAsk.Join, riding.Doing);
            yield return Until(() => Said("roster 2 joined 0 left"), 30, "the match's world to show both players");
            role.Write($"connected {runner.status.player}");

            Launcher gun = null;
            yield return Until(() => (gun = ShownLauncher()) != null, 30, "the match to show the scene's Launcher as its own entity");
            Rides();
            yield return Until(() => Seen.spinnerLocalShown > 0, 15, "the PurrNet client to hear Shown for the existing start-scene Spinner");
            Assert.AreEqual(1, Seen.spinnerLocalShown, "joining client heard Shown once for Spinner");
            Assert.AreEqual(0, Seen.spinnerLocalSpawned, "joining client did not invent Spawned for an already-spawned scene object");
            Assert.AreSame(launcher, gun.gameObject, "the match shows through the Launcher the scene had");
            Assert.AreEqual(1, Launchers());
            var before = gun.fired;
            gun.Fire(new Vector3(0, 0, 1));
            yield return Until(() => gun.fired > before, 60, "the shot to count in the match's world as this machine sees it");
            yield return Until(() => role.Peer("fired") != null, 60, "the host to see the shot in its world");
            Assert.AreEqual(gun.fired.ToString(CultureInfo.InvariantCulture), role.Peer("fired"));

            // What came between two frames is read before the runner's frame, and not after it by the manager's Update,
            // which would leave it to the next frame. This coroutine goes on after both, so any datagram counted from here
            // to just after the runner's next frame was read by the runner.
            Assert.AreEqual(typeof(NetworkManager).GetMethod("ReceiveNow") != null, riding is IPurrNetworkReceive, "a PurrNet that can receive early is asked to");
            long after = riding.Received, early = 0, all = after;
            var watch = Make("After the runner").AddComponent<AfterRunner>();
            watch.ran = () => early += riding.Received - after;
            var from = runner.status.verifiedTick;
            yield return Until(() =>
            {
                after = riding.Received;
                return runner.status.verifiedTick >= from + 150;
            }, 120, "150 more ticks to be verified");
            Object.DestroyImmediate(watch);
            all = riding.Received - all;
            role.Write($"read {early} of {all} before the frame");
            // (An editor's frames are as short as they can be here, so some come while one runs, and the manager reads those)
            if (riding is IPurrNetworkReceive) Assert.Greater(early, 0, "the match's datagrams are read before the frame they came in time for");
            else Assert.AreEqual(0, early, "with a PurrNet that can't, the manager's Update reads them all");
            Assert.AreEqual(0u, runner.status.resyncs, "no tick the server confirmed came out otherwise on this machine");
            Assert.AreEqual(0u, runner.status.worldResends, "this machine kept up with the match");
            role.Write($"counted sent {riding.Sent} received {riding.Received} dropped {riding.Dropped} ping {runner.status.pingMs} resyncs {runner.status.resyncs} resends {runner.status.worldResends}");
            yield return Seconds(0.5f);

            Assert.IsTrue(runner.Pause(), "time travel pauses what's shown to show kept ticks");
            var travel = runner.travel;
            var count = 0;
            for (var tick = travel.last >= travel.kept + 39 ? travel.last - 39 : travel.kept; tick <= travel.last; tick++)
            {
                Assert.IsTrue(runner.ShowTick(tick), $"tick {tick} of {travel.kept} to {travel.last} shows");
                role.Write($"hash {tick} {runner.travel.hash:x16}");
                count++;
            }
            Assert.IsTrue(runner.Resume());
            Assert.GreaterOrEqual(count, 20);
            role.Write("hashed");

            // PurrNet's connection ends: the match ends on this machine, and the host sees a player leave
            manager.StopClient();
            yield return Until(() => runner.state == PurrSessionState.Offline, 15, "to be offline once PurrNet's connection ended");
            yield return Until(() => Said("gone ServerLeft: PurrNet's connection to the server ended"), 15, "the game to hear why its match ended");
            // The game ends with the network it started on: nothing plays alone here, and the runner waits again
            yield return Until(() => runner.waiting && !runner.running, 15, "the game to end once PurrNet's connection ended");
            Assert.IsFalse(Shown(launcher), "the scene's objects show no entity with no game");
            Assert.IsTrue(manager != null && arena.isLoaded, "the scene and the manager in it are there after the game");
            yield return Until(() => role.Peer("left") != null, 60, "the host to see this machine's player leave");
            Assert.AreEqual(0, riding.Dropped);

            // The same Play connects again, and is in the server's match again, in the scene it had
            var ends = Times("gone ServerLeft: PurrNet's connection to the server ended");
            manager.StartClient();
            yield return Until(() => runner.running && runner.state == PurrSessionState.Connected && runner.status.server == 0 && runner.status.player != 0, 60, "the game to start in the server's match again");
            yield return Until(() => ShownLauncher() != null, 30, "the match to show the scene's Launcher again");
            Rides();
            Assert.AreSame(launcher, ShownLauncher().gameObject, "through the Launcher the scene had");
            from = runner.status.verifiedTick;
            yield return Until(() => runner.status.verifiedTick >= from + 30, 60, "30 ticks of the match joined again to be verified");
            role.Write("back");

            // The server goes: the match ends here saying so, and the game with it
            yield return Until(() => Times("gone ServerLeft: PurrNet's connection to the server ended") > ends, 120, "the game to hear its second match end as the server stopped");
            yield return Until(() => runner.waiting && !runner.running, 15, "the game to end once the server went");
            role.Write("done");
        }
    }

    // A project that starts in a menu: the scene Play starts in has the NetworkManager, kept across scenes, and no
    // simulated object, so there is no runner. The server loads the game's scene with PurrNet's scene module, and
    // later a second one beside it, and unloads that.
    public abstract class ManagerScenesFixture : ManagerFixture
    {
        protected const string Stops = "Assets/Scenes/Stops.unity";

        protected IEnumerator Menu(ushort port)
        {
            Seen.Reset();
            PurrRunner.LaterRunners = true; // As in a game: this one is the package's to make (OwnRunners.cs)
            var arena = SceneManager.GetSceneByPath(Arena); // A test before this one may have left it open
            if (arena.isLoaded)
            {
                if (SceneManager.sceneCount == 1) SceneManager.CreateScene("Menu");
                yield return SceneManager.UnloadSceneAsync(arena);
            }
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "nothing simulated is open, and there is no runner");
            Assert.IsNull(Object.FindAnyObjectByType<Identities.Launcher>());
            Manager(port, true);
            for (var i = 0; i < 5; i++) yield return null;
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "a NetworkManager alone makes no runner");
        }

        // The runner that was made as PurrNet loaded the game's scene, its game on the manager's connection
        protected IEnumerator Began()
        {
            yield return Until(() => (runner = Object.FindAnyObjectByType<PurrRunner>()) != null, 60, "a runner to be made as PurrNet loaded a scene with simulated objects");
            runner.keepSeconds = 300;
            yield return Until(() => runner.running, 60, "the game to start");
            riding = runner.network as PurrManagerNetwork;
            Assert.IsNotNull(riding, "the runner's matches are on the manager's connection");
            runner.StartCoroutine(Counting());
            yield return Until(() => (launcher = GameObject.Find("Launcher")) != null && Shown(launcher), 60, "the match to show the Arena's Launcher");
            Assert.AreEqual(1, Instances(), "one instance of the Arena: the one PurrNet loaded");
            Assert.AreEqual(1, Launchers());
            Assert.IsTrue(manager != null, "the NetworkManager is there still");
        }

        protected static int Loaded(string path)
        {
            var count = 0;
            for (var i = 0; i < SceneManager.sceneCount; i++)
            {
                var scene = SceneManager.GetSceneAt(i);
                if (scene.isLoaded && scene.path == path) count++;
            }
            return count;
        }

        protected static Identities.Lantern ShownLantern()
        {
            foreach (var one in SceneObjects.All<Identities.Lantern>())
            {
                if (Shown(one.gameObject)) return one;
            }
            return null;
        }

        // The scene stays out: the match has it no more, so nothing loads it again
        protected IEnumerator StaysOut(string what)
        {
            yield return Until(() => Loaded(Stops) == 0 && Object.FindAnyObjectByType<Identities.Lantern>() == null, 30, what);
            var until = Time.realtimeSinceStartup + 2;
            while (Time.realtimeSinceStartup < until)
            {
                Assert.AreEqual(0, Loaded(Stops), "the scene PurrNet unloaded isn't loaded again: the match has it no more");
                yield return null;
            }
        }
    }

    // PurrNet's server with no client on this machine: its match has no player here, waits for its first one, and has the
    // scenes PurrNet loaded meanwhile. The machine's own client, started later, is that player.
    [Category("OneEditor")]
    public class ManagerServerScenesTests : ManagerScenesFixture
    {
        [TearDown]
        public void OwnAgain() => PurrRunner.LaterRunners = false; // The editor's other tests make theirs

        [UnityTest, Timeout(300000)]
        public IEnumerator AServerWithNoPlayerHasTheScenesPurrNetLoads()
        {
            yield return Menu(5735);
            manager.StartServer();
            yield return Until(() => manager.isServer && manager.serverState == ConnectionState.Connected, 30, "PurrNet's server to start");
            manager.sceneModule.LoadSceneAsync("Arena", LoadSceneMode.Single);
            yield return Until(() => (runner = Object.FindAnyObjectByType<PurrRunner>()) != null, 60, "a runner to be made as PurrNet loaded a scene with simulated objects");
            runner.keepSeconds = 300;
            yield return Until(() => runner.running && runner.status.open != 0, 60, "the server's match to take players");
            riding = runner.network as PurrManagerNetwork;
            Assert.IsNotNull(riding, "the runner's matches are on the manager's connection");
            runner.StartCoroutine(Counting());
            Assert.IsTrue(runner.unplayed, "nobody plays on this machine");
            Assert.AreEqual(1, runner.status.server);

            // While it waits: a scene beside it, one that comes and goes, and one that goes and comes back
            manager.sceneModule.LoadSceneAsync("Stops", LoadSceneMode.Additive);
            yield return Until(() => Loaded(Stops) == 1, 30, "PurrNet to load the second scene");
            for (var i = 0; i < 20; i++) yield return null;
            manager.sceneModule.UnloadSceneAsync(SceneManager.GetSceneByPath(Stops));
            yield return Until(() => Loaded(Stops) == 0, 30, "PurrNet to unload it");
            for (var i = 0; i < 20; i++) yield return null;
            manager.sceneModule.LoadSceneAsync("Stops", LoadSceneMode.Additive);
            yield return Until(() => Loaded(Stops) == 1, 30, "PurrNet to load it again");
            var until = Time.realtimeSinceStartup + 1;
            while (Time.realtimeSinceStartup < until) yield return null;
            Assert.AreEqual(0u, runner.status.verifiedTick, "the match's first tick waits for its first player");
            Assert.IsTrue(runner.unplayed);

            manager.StartClient();
            yield return Until(() => !runner.unplayed && Said("roster 1 joined 0 left"), 60, "this machine's player to join the match its server runs");
            yield return Until(() => (launcher = GameObject.Find("Launcher")) != null && Shown(launcher), 60, "the match to show the Arena's Launcher");
            Identities.Lantern lantern = null;
            yield return Until(() => (lantern = ShownLantern()) != null, 60, "the match to show the second scene's Lantern");
            Assert.AreEqual(1, Instances(), "one instance of the Arena: the one PurrNet loaded");
            Assert.AreEqual(1, Loaded(Stops), "...and one of the second scene");
            var from = runner.status.verifiedTick;
            yield return Until(() => runner.status.verifiedTick >= from + 120, 30, "two seconds of the match");
            Assert.AreEqual(1, Loaded(Stops), "it stays: it was loaded again before the match began");
            Assert.IsTrue(Shown(lantern.gameObject));
            Assert.AreEqual(1, runner.status.server);
            Assert.AreEqual(PurrSessionState.Connected, runner.state);

            // ...and it leaves the match as PurrNet unloads it
            manager.sceneModule.UnloadSceneAsync(lantern.gameObject.scene);
            yield return StaysOut("the second scene to go");
            Assert.IsTrue(Shown(launcher), "the Arena is the match's still");
            Assert.AreEqual(0, riding.Dropped);
        }
    }

    [Category("ManagerScenesHost")]
    public class ManagerScenesHostTests : ManagerScenesFixture
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator ASceneTheServerLoadsWithPurrNetIsTheMatchs()
        {
            var role = Role.Read("host");
            yield return Menu(role.port);

            manager.StartHost();
            yield return Until(() => manager.isServer && manager.serverState == ConnectionState.Connected, 30, "PurrNet's server to start");
            for (var i = 0; i < 5; i++) yield return null;
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "no scene with simulated objects yet, and no runner");

            // The game's own code, as a PurrNet project loads its level
            manager.sceneModule.LoadSceneAsync("Arena", LoadSceneMode.Single);
            yield return Began();
            yield return Until(() => Seen.spinnerLocalSpawned > 0 && Seen.spinnerVerifiedSpawned > 0 && Seen.spinnerLocalShown > 0, 15,
                "host's Arena Spinner to hear local Spawned, verified Spawned and Shown");
            Assert.AreEqual(1, Seen.spinnerLocalSpawned);
            Assert.AreEqual(1, Seen.spinnerVerifiedSpawned);
            Assert.AreEqual(1, Seen.spinnerLocalShown);
            Assert.AreEqual(PurrNetworkAsk.Host, riding.Doing);
            yield return Until(() => runner.status.open != 0, 30, "the match to take players");
            role.Write($"room {role.port}");
            yield return Until(() => Said("roster 2 joined 0 left"), Role.Patience, "the other editor's player to join the match");
            yield return Until(() => role.Peer("arena") != null, 60, "the client to be shown the Arena");

            // A second scene beside it, and the match has its objects
            manager.sceneModule.LoadSceneAsync("Stops", LoadSceneMode.Additive);
            Identities.Lantern lantern = null;
            yield return Until(() => (lantern = ShownLantern()) != null, 60, "the match to show the Lantern of the scene PurrNet loaded");
            yield return Until(() => lantern.spawned > 0 && Seen.lanternViewSpawned > 0 && Seen.lanternLocalSpawned > 0
                && Seen.lanternVerifiedSpawned > 0 && Seen.lanternLocalShown > 0, 15,
                "host's additively loaded Lantern to hear simulated Spawned, View(() => ...), local Spawned, verified Spawned and Shown");
            Assert.AreEqual(1, lantern.spawned);
            Assert.AreEqual(1, Seen.lanternViewSpawned);
            Assert.AreEqual(1, Seen.lanternLocalSpawned);
            Assert.AreEqual(1, Seen.lanternVerifiedSpawned);
            Assert.AreEqual(1, Seen.lanternLocalShown);
            Assert.AreEqual(1, Loaded(Stops), "one instance of it: the one PurrNet loaded");
            Assert.AreEqual(1, Instances());
            Assert.IsTrue(Shown(launcher), "the Arena is the match's still");
            role.Write("second");
            yield return Until(() => role.Peer("second-shown") != null, 60, "the client to be shown the second scene's Lantern");

            // ...and it leaves the match as PurrNet unloads it
            manager.sceneModule.UnloadSceneAsync(lantern.gameObject.scene);
            yield return StaysOut("the second scene to go");
            Assert.IsTrue(Shown(launcher), "the Arena is the match's still");
            role.Write("unloaded");
            yield return Until(() => role.Peer("second-gone") != null, 60, "the second scene to go on the client");
            Assert.AreEqual(1, runner.status.server);
            Assert.AreEqual(PurrSessionState.Connected, runner.state);
            Assert.AreEqual(0, riding.Dropped);
            role.Write("done");
            yield return Until(() => role.Peer("done") != null, 60, "the client to end");
        }
    }

    [Category("ManagerScenesClient")]
    public class ManagerScenesClientTests : ManagerScenesFixture
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator AClientIsShownTheScenesPurrNetLoadsForIt()
        {
            var role = Role.Read("client");
            yield return Menu(5000);

            string room = null;
            yield return Until(() => (room = role.Peer("room")) != null, Role.Patience, "the host's editor to load its scene and say its port");
            loopback.serverPort = ushort.Parse(room, CultureInfo.InvariantCulture);
            manager.StartClient();
            // PurrNet has this machine load the server's scene, and the runner made for it joins the server's match
            yield return Began();
            yield return Until(() => Seen.spinnerLocalShown > 0, 15, "client's Arena Spinner to hear Shown");
            Assert.AreEqual(1, Seen.spinnerLocalShown);
            Assert.AreEqual(PurrNetworkAsk.Join, riding.Doing);
            yield return Until(() => runner.state == PurrSessionState.Connected && runner.status.server == 0 && Said("roster 2 joined 0 left"), 60, "to be in the server's match");
            role.Write("arena");

            yield return Until(() => role.Peer("second") != null, 120, "the host to load a second scene");
            Identities.Lantern lantern = null;
            yield return Until(() => (lantern = ShownLantern()) != null, 60, "the match to show the Lantern in the scene PurrNet loaded here");
            yield return Until(() => lantern.spawned > 0 && Seen.lanternViewSpawned > 0 && Seen.lanternLocalSpawned > 0
                && Seen.lanternVerifiedSpawned > 0 && Seen.lanternLocalShown > 0, 15,
                "client's additively loaded Lantern to hear simulated Spawned, View(() => ...), local Spawned, verified Spawned and Shown");
            Assert.AreEqual(1, lantern.spawned);
            Assert.AreEqual(1, Seen.lanternViewSpawned);
            Assert.AreEqual(1, Seen.lanternLocalSpawned);
            Assert.AreEqual(1, Seen.lanternVerifiedSpawned);
            Assert.AreEqual(1, Seen.lanternLocalShown);
            Assert.AreEqual(1, Loaded(Stops), "one instance of it: PurrNet's, and none the runner loaded beside it");
            Assert.AreEqual(1, Instances());
            role.Write("second-shown");

            yield return Until(() => role.Peer("unloaded") != null, 120, "the host to unload the second scene");
            yield return StaysOut("PurrNet to unload the second scene here");
            Assert.IsTrue(Shown(launcher), "the Arena is the match's still");
            var from = runner.status.verifiedTick;
            yield return Until(() => runner.status.verifiedTick >= from + 60, 120, "60 more ticks to be verified");
            Assert.AreEqual(0u, runner.status.resyncs, "no tick the server confirmed came out otherwise on this machine");
            Assert.AreEqual(0, riding.Dropped);
            role.Write("second-gone");
            yield return Until(() => role.Peer("done") != null, 60, "the host to end");
            role.Write("done");
        }
    }

    // Three editors on PurrNet's NetworkManager (LoopbackUdp on 127.0.0.1) whose game has hostMigration = true:
    // the host stops its PurrNet server, the named heir takes the match over as PurrNet's new host on the same port,
    // and the third reconnects to it. Started together by unity/tests/transports.mjs (--only manager-migrate).
    [Category("ManagerMigrationHost")]
    public class ManagerMigrateHostTests : ManagerFixture
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator HostsOnManagerAndStops()
        {
            var role = Role.Read("host");
            var other = Migrating.Third();
            yield return Opened(role.port);

            manager.StartHost();
            yield return Until(() => runner.running && runner.status.open != 0 && runner.room.Length > 0, 30, "the game to start and open on PurrNet");
            runner.NetworkState(out var asked);
            Assert.AreEqual(1, asked.migrates, "the game's matches change hands: built with settings { hostMigration = true; }");
            Assert.AreEqual(0, asked.moved);
            Assert.IsFalse(riding.Named, "nobody to name yet");
            role.Write($"room {role.port}");

            yield return Until(() => Said("roster 2 joined 0 left"), Role.Patience, "the heir's editor to join");
            yield return Until(() => riding.Named, 30, "PurrManagerNetwork to name the heir");
            role.Write("named");
            yield return Until(() => Said("roster 3 joined 0 left"), Role.Patience, "the third editor to join");
            yield return Until(() => role.Peer("in") != null && other.Peer("in") != null, 60, "both players to say they are in");
            Assert.IsTrue(riding.Named);
            yield return Seconds(2);

            role.Write("leaving");
            manager.StopClient();
            manager.StopServer();
            yield return Until(() => runner.waiting && !runner.running, 15, "the leaving host's game to end once PurrNet stopped");
            yield return Until(() => loopback.listenerState == ConnectionState.Disconnected, 15, "the port to be free for the heir");
            role.Write("left");

            yield return Until(() => role.Peer("done") != null && other.Peer("done") != null, Role.Patience, "the two others to play the match on");
            Assert.AreEqual(0, riding.Dropped);
            role.Write("done");
        }
    }

    [Category("ManagerMigrationHeir")]
    public class ManagerMigrateHeirTests : ManagerFixture
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator TakesOverOnManager()
        {
            var role = Role.Read("heir");
            var other = Migrating.Third();
            yield return Opened(FreePort());

            string room = null;
            yield return Until(() => (room = role.Peer("room")) != null, Role.Patience, "the host to say its port");
            loopback.serverPort = ushort.Parse(room, CultureInfo.InvariantCulture);
            manager.StartClient();
            yield return Until(() => runner.running && runner.state == PurrSessionState.Connected && runner.status.server == 0 && runner.status.player != 0, 60, "to be in the host's match");
            yield return Until(() => Said("roster 3 joined 0 left"), Role.Patience, "all three players in the match");
            var me = runner.status.player;
            runner.NetworkState(out var before);
            Assert.AreEqual(1, before.migrates);
            Assert.AreEqual(0, before.moved);
            Assert.IsFalse(riding.Moved);
            role.Write($"in {me}");
            var gone = Times("gone ");

            yield return Until(() => role.Peer("leaving") != null, Role.Patience, "the host to stop");
            var since = Time.realtimeSinceStartup;
            var outOfIt = false;
            yield return Until(() =>
            {
                outOfIt |= runner.state == PurrSessionState.Offline;
                return runner.status.server != 0 && runner.state == PurrSessionState.Connected;
            }, Migrating.Move, "this machine to promote to host via NetworkManager");
            var took = Time.realtimeSinceStartup - since;
            Assert.IsFalse(outOfIt, "never left the match during handover");
            Assert.AreEqual(me, runner.status.player, "kept the same player number");
            Assert.IsTrue(manager.isServer && manager.serverState == ConnectionState.Connected, "PurrNet's NetworkManager is hosting");
            Assert.IsTrue(riding.Moved);
            Assert.AreEqual(PurrManagerNetwork.Place, runner.room);
            Assert.AreEqual($"127.0.0.1:{role.port}", LoopbackMatchTransport.Bound(loopback, true), "promoted server binds 127.0.0.1 on the host's port");
            Assert.AreEqual(gone, Times("gone "), $"the game heard no Disconnected during handover: {Last("gone ")}");
            role.Write($"hosting {took.ToString("F2", CultureInfo.InvariantCulture)}");

            yield return Until(() => Said("roster 3 joined 1 left"), 60, "the old host's player to leave");
            yield return Until(() => other.Peer("followed") != null, 60, "the third editor to reconnect");

            Launcher gun = null;
            yield return Until(() => (gun = ShownLauncher()) != null, 30, "the Launcher to be shown");
            var fired = gun.fired;
            var shot = other.Peer("shot");
            Assert.IsNotNull(shot, "the third editor fired before handover");
            Assert.AreEqual(shot, fired.ToString(CultureInfo.InvariantCulture), "pre-migration state is preserved");
            Assert.AreNotEqual("0", shot);

            role.Write($"fire {fired}");
            yield return Until(() => gun.fired > fired, 120, "the third editor's Fire command to reach the new host");
            role.Write($"fired {gun.fired}");

            yield return Until(() => other.Peer("hashed") != null, 120, "the third editor to write its post-migration hashes");
            var theirs = other.PeerHashes();
            Assert.GreaterOrEqual(theirs.Count, 20);
            Assert.IsTrue(runner.Pause(), "time travel pauses to compare ticks");
            var same = 0;
            foreach (var pair in theirs)
            {
                Assert.IsTrue(runner.ShowTick(pair.Key));
                Assert.AreEqual(pair.Value.ToString("x16"), runner.travel.hash.ToString("x16"));
                Assert.AreNotEqual(0ul, runner.travel.hash);
                same++;
            }
            Assert.IsTrue(runner.Resume());
            Assert.IsFalse(Said("roster 4 joined"), "nobody joined anew");
            Assert.AreEqual(gone, Times("gone "), "no Disconnected heard");
            Assert.AreEqual(0, riding.Dropped);
            role.Write("done");
            yield return Until(() => other.Peer("done") != null && manager.players.Count <= 1, 60, "the third editor to leave before this test ends");
        }
    }

    [Category("ManagerMigrationOther")]
    public class ManagerMigrateOtherTests : ManagerFixture
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator FollowsOnManager()
        {
            var role = Role.Read("other");
            var heir = Migrating.Third();
            yield return Opened(FreePort());

            string room = null;
            yield return Until(() => (room = role.Peer("room")) != null && role.Peer("named") != null, Role.Patience, "the host to open and name the heir");
            loopback.serverPort = ushort.Parse(room, CultureInfo.InvariantCulture);
            manager.StartClient();
            yield return Until(() => runner.running && runner.state == PurrSessionState.Connected && runner.status.server == 0 && runner.status.player != 0, 60, "to join the host's match");
            yield return Until(() => Said("roster 3 joined 0 left"), Role.Patience, "all three players in the match");
            var me = runner.status.player;

            Launcher first = null;
            yield return Until(() => (first = ShownLauncher()) != null, 30, "the Launcher to be shown");
            var shots = first.fired;
            first.Fire(new Vector3(0, 0, 1));
            yield return Until(() => first != null && first.fired > shots, 60, "pre-migration shot to count");
            role.Write($"shot {first.fired}");
            role.Write($"in {me}");
            var gone = Times("gone ");

            yield return Until(() => role.Peer("leaving") != null, Role.Patience, "the host to stop");
            var since = Time.realtimeSinceStartup;
            var outOfIt = false;
            yield return Until(() =>
            {
                outOfIt |= runner.state == PurrSessionState.Offline;
                return riding.Moved && riding.Up && runner.state == PurrSessionState.Connected && Said("roster 3 joined 1 left");
            }, Migrating.Move + 20, "this machine to reconnect to the heir via NetworkManager");
            var took = Time.realtimeSinceStartup - since;
            Assert.IsFalse(outOfIt, "never left the match during handover");
            Assert.AreEqual(me, runner.status.player, "kept the same player number");
            Assert.AreEqual(0, runner.status.server);
            Assert.AreEqual(PurrManagerNetwork.Place, runner.room);
            Assert.AreEqual(gone, Times("gone "), $"no Disconnected heard during handover: {Last("gone ")}");
            role.Write($"followed {took.ToString("F2", CultureInfo.InvariantCulture)}");

            Launcher gun = null;
            yield return Until(() => heir.Peer("fire") != null && (gun = ShownLauncher()) != null, 60, "heir to ask for a shot");
            var before = gun.fired;
            gun.Fire(new Vector3(0, 0, 1));
            yield return Until(() => gun.fired > before, 60, "post-migration shot to count");
            yield return Until(() => heir.Peer("fired") != null, 60, "heir to confirm shot");
            Assert.AreEqual(gun.fired.ToString(CultureInfo.InvariantCulture), heir.Peer("fired"));

            var from = runner.status.verifiedTick;
            yield return Until(() => runner.status.verifiedTick >= from + 150, 120, "150 post-migration ticks verified");
            Assert.AreEqual(0u, runner.status.resyncs, "zero resyncs after handover");
            yield return Seconds(0.5f);
            Assert.IsTrue(runner.Pause(), "time travel pauses to hash verified ticks");
            var travel = runner.travel;
            var count = 0;
            for (var tick = travel.last >= travel.kept + 39 ? travel.last - 39 : travel.kept; tick <= travel.last; tick++)
            {
                Assert.IsTrue(runner.ShowTick(tick));
                role.Write($"hash {tick} {runner.travel.hash:x16}");
                count++;
            }
            Assert.IsTrue(runner.Resume());
            Assert.GreaterOrEqual(count, 20);
            role.Write("hashed");
            yield return Until(() => heir.Peer("done") != null, 120, "heir to finish comparing hashes");
            Assert.IsFalse(Said("roster 4 joined"));
            Assert.AreEqual(0, riding.Dropped);
            // The machine the new host named next: its own StopClient is it leaving, and no host lost to take over from
            manager.StopClient();
            yield return Until(() => runner.waiting && !runner.running, 15, "game to end once this client stops");
            Assert.IsTrue(Said("gone Left"), "the game heard that this machine left");
            Assert.IsFalse(manager.isServer, "and nothing was taken over");
            role.Write("done");
        }
    }
}
