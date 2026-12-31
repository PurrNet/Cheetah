using System;
using System.Collections.Generic;
using PurrNet.Modules;
using PurrNet.Packing;
using PurrNet.Transports;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace PurrNet.Cheetah.Unity
{
    /// <summary>Match data sent as a PurrNet broadcast. Sent by the package only.</summary>
    public struct PurrMatchDatagram : IPacked
    {
        internal byte[] bytes;
        internal int at, size;

        public void Write(BitPacker packer)
        {
            packer.WriteBits((ulong)size, 11); // No session writes more than 1,200 bytes
            packer.WriteBytes(new ReadOnlySpan<byte>(bytes, at, size));
        }

        public void Read(BitPacker packer)
        {
            size = (int)packer.ReadBits(11);
            bytes = PurrManagerNetwork.Room(size, out at);
            packer.ReadBytes(new Span<byte>(bytes, at, size));
        }
    }

    /// <summary>Tells clients whether the server has a match to join. Sent by the package only.</summary>
    public struct PurrMatchNews : IPackedAuto
    {
        public bool open;
        public bool ask;
    }

    /// <summary>
    /// Runs matches on the connection of the project's <c>NetworkManager</c>. The PurrNet server runs the match, and
    /// clients join it once PurrNet accepts them. The runner waits until PurrNet is connected. <para> Scenes the match
    /// loads use PurrNet's scene module, and scenes loaded with that module enter the match if they have simulated
    /// objects. </para> <para> You don't add this yourself: the runner creates it in a project with a
    /// <c>NetworkManager</c>. </para>
    /// </summary>
    public unsafe partial class PurrManagerNetwork : IPurrNetworkSaysLost, IPurrNetworkFlushes, IPurrNetworkStart, IPurrNetworkScenes, IPurrNetworkPlayers, IPurrNetworkAuthentication
#if PURR_PURRNET_RECEIVE
        , IPurrNetworkReceive
#endif
    {
        // What others join the match by, where the game asks (Session.room): PurrNet's connection, which has no
        // address of the match's own
        public const string Place = "purrnet";

        // Datagrams sent and received since it was made, with their bytes, and those dropped here (from a player
        // the match doesn't have, or longer than a session takes): for a test, a graph or a bug report
        public long Sent { get; private set; }
        public long Received { get; private set; }
        public long SentBytes { get; private set; }
        public long ReceivedBytes { get; private set; }
        public long Dropped { get; private set; }

        // What the match asked of the network last, and whether PurrNet's connection carries it now
        public PurrNetworkAsk Doing => doing;
        public bool Up => up;
        public NetworkManager Manager => manager;
        // Hosting a game whose matches change hands: one of its players is named to take the match over
        public bool Named => named;
        // The match it carries changed hands: its host went, and it goes on here or on the machine this one joined
        public bool Moved => moved;

        const int Longest = 1200;  // PURR_NET_MTU: no session takes a longer datagram
        const int Around = 8;      // What a broadcast puts around one: its type (4 bytes) and the length above
        const float Patience = 1;  // Seconds a request of the session is given before it's made again

        struct End
        {
            public uint serial, peer;
            public bool match;
            public PurrDisconnect reason;
            public string message;
        }

        readonly NetworkManager manager;
        PurrRunner runner;
        PurrNetworkAsk doing;      // What the match asked for, as last acted on...
        uint acted;                // ...and the number it gave that asking
        bool up, said;             // PurrNet's connection carries it, and the match was told
        bool serving, joining;     // PurrNet's server runs here; this machine is a client PurrNet let in
        bool heard;                // A client: its server said there is a match to join
        bool told;                 // A server: its players were told there is one
        bool threw;
        bool moved;          // The asking is of a match that changed hands: its host went
        bool migrates;       // The game's matches change hands (settings { hostMigration = true; })
        bool routes;         // Hosting: the manager's transport says how a player's machine is reached
        bool named;          // Hosting: a player is named to take the match over...
        uint successor;      // ...its PurrNet player id
        float nameAt;        // When to ask again, where nobody could be named
        bool warnedNoRoutes; // Warned once that the manager's transport doesn't support host migration
        string moveAddress;  // Moved: target host address (null for PurrTransport room)
        ushort movePort;     // Moved: target host port (0 for none)
        bool moveStarted;    // Moved: StartHost / StartClient was called for this attempt
        float moveAt;        // Moved: earliest time to start or retry StartHost / StartClient
        int moveFrame;       // Moved: the frame StartClient was called in
        bool moveClaimed;    // Moved Host on PurrTransport: relay claim completed
        System.Threading.Tasks.Task<MigrationJoinInfo> claim; // Moved Host on PurrTransport: relay claim in flight
        float claimAt;       // ...when to ask again after host_connected, 0 for never
        PlayerID lastLocalPlayer; // Client's PurrNet PlayerID before disconnect, for ClaimHostMigrationAsync
        ITransport rawHeard;      // Transport subscribed to for client disconnect reason during Join
        bool hasClientDisconnect;
        DisconnectReason clientDisconnect;
        // The client went through Disconnecting on its way out, as one this machine stops does. UDP Transport says no
        // reason then, and a server it lost ends it with no Disconnecting
        bool stopsItself;
        PurrNetworkAsk wanted;     // What was asked of the session, until it is what the match asks
        float wantedAt;
        int aloneAt = -1;          // The frame since which its server has had no client starting, -1 for one that has
        float playsAt;             // When this machine's player was last asked into the match its server runs
        Channel channel = Channel.Unreliable;
        readonly HashSet<uint> players = new HashSet<uint>(); // A server: the players PurrNet has, but its own
        readonly List<End> ended = new List<End>(4);
        byte[] incoming = new byte[16 * 1024]; // What arrived since the last frame, as purr/embed.h's records
        int incomingSize;
        byte[] outgoing = new byte[16 * 1024]; // The match's batch, where PurrNet can read it
        ScenesModule scenes;       // PurrNet's scenes on this machine, of this start: the server's, or a client's
        bool scenesSaid;           // The runner was told what PurrNet has loaded
        readonly HashSet<Scene> scenesHad = new HashSet<Scene>(new SameScene()); // The scenes the runner was told of
        readonly HashSet<string> scenesRefused = new HashSet<string>(); // Said once each

        // A scene by Unity's own `==` and hash, with nothing boxed. Not by its handle, which newer editors make a
        // SceneHandle whose reading as a whole number is an error (CS0619), where older ones have a whole number
        sealed class SameScene : IEqualityComparer<Scene>
        {
            public bool Equals(Scene a, Scene b) => a == b;
            public int GetHashCode(Scene scene) => scene.GetHashCode();
        }

        // Where a datagram is read to as PurrNet unpacks it, before the one it came from is known
        static byte[] reading = new byte[4 * 1024];

        internal static byte[] Room(int size, out int at)
        {
            at = 0;
            if (size > reading.Length) reading = new byte[size];
            return reading;
        }

        // PurrNet numbers a broadcast's type before the first is sent or heard
        static PurrManagerNetwork()
        {
            global::PurrNet.Utils.Hasher.PrepareType<PurrMatchDatagram>();
            global::PurrNet.Utils.Hasher.PrepareType<PurrMatchNews>();
            global::PurrNet.Utils.Hasher.PrepareType<PurrMatchIdentities>();
            global::PurrNet.Utils.Hasher.PrepareType<PurrMatchObserve>();
        }

        public PurrManagerNetwork(NetworkManager manager)
        {
            this.manager = manager;
            PurrMatchAuthentication.Give(manager); // One that came with no scene (a prefab's)
            Listen();
        }

        // PurrNet finds out who a player is, so the match doesn't ask it again: the game's own check, which
        // PurrMatchAuthentication runs on this connection, or another the project gave its manager
        public bool Authenticates => manager != null && manager.authenticator != null;

        bool listening;

        // Hears the manager: from when it is made, and again when a runner that stopped it asks how the next game
        // starts (a game ends with the network it started on, and its runner waits for the next)
        void Listen()
        {
            if (listening || manager == null) return;
            listening = true;
            manager.Subscribe<PurrMatchDatagram>(FromPlayer, true);
            manager.Subscribe<PurrMatchDatagram>(FromServer, false);
            manager.Subscribe<PurrMatchNews>(News, false);
            manager.Subscribe<PurrMatchNews>(Asked, true);
            manager.Subscribe<PurrMatchIdentities>(IdentitiesSaid, false);
            manager.Subscribe<PurrMatchObserve>(Observing, true);
            manager.onPlayerJoined += Joined;
            manager.onPlayerLeft += Left;
            manager.onServerConnectionState += ServerState;
            manager.onClientConnectionState += ClientState;
            SceneManager.sceneUnloaded += SceneWent;
        }

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void Hook()
        {
            SceneObjectsModule.onPreSceneLoad -= BeforeSceneIdentities;
            SceneObjectsModule.onPreSceneLoad += BeforeSceneIdentities;
        }

        // The largest datagram PurrNet's transport carries in one unreliable message, less what a broadcast puts
        // around it: 0 for 1,200 or more
        public int Datagram
        {
            get
            {
                if (manager == null) return 0;
                int says = PurrMatchTransport.Carried(manager.transport, manager.isServer);
                if (says <= 0) return 0;
                says -= Around;
                return says >= Longest ? 0 : says;
            }
        }

        // How the game starts, which a runner asks while it waits: hosting its own match as PurrNet's server
        // starts, in the server's match once a client is let in and the server said it has one, and not before
        public string Start
        {
            get
            {
                if (manager == null) return ""; // The manager went: the game is in no match
                Listen();
                Look();
                // (A server that is a client too starts once PurrNet gave its client its id: its own player joins
                // the match under it. One that is none has no player in the match, until its client starts: Ask)
                if (serving) return Unplayed ? "--host --no-player" : manager.isLocalPlayerReady ? "--host" : null;
                return joining && heard ? "--join " + Place : null;
            }
        }

        // A server with no client of its own, which PurrNet has no player for
        bool Alone => manager.clientState == ConnectionState.Disconnected && !manager.isLocalPlayerReady;

        // ...and that isn't about to have one: StartHost starts its client a frame after its server
        bool Unplayed => aloneAt >= 0 && Time.frameCount - aloneAt >= AloneFrames;
        const int AloneFrames = 3;

        // ---- Each frame ----

#if PURR_PURRNET_RECEIVE
        // The manager's Update reads its transport after the runner's has run the frame: without this, each datagram
        // waits a whole frame on either machine. Only what PurrNet dispatches as it arrives (the match's datagrams are)
        // is heard here, and the rest waits for its tick as ever.
        public void Receive()
        {
            if (manager == null) return;
            try
            {
                manager.ReceiveNow();
            }
            catch (Exception e)
            {
                Debug.LogException(e, manager);
            }
        }
#endif

        public void BeforeFrame(PurrRunner from)
        {
            runner = from;
            if (manager == null) return;
            Listen();
            if (moved && !up) Move();
            Look();
            // What PurrNet calls this machine's own player, which a match it hosts tells every machine: a client's is
            // told by its server, by the id its datagrams come under
            from.NetworkSelf(serving && manager.isClient && manager.isLocalPlayerReady ? (uint)manager.localPlayer.id.value : 0u);
            if (scenes != null && !scenesSaid) SayScenes(from);
            if (up && !said) Say(from);
            if (waiting.Count > 0 || finishing.Count > 0) IdentitiesFrame();
            if (serving && held.Count > 0) Owners();
            if (incomingSize > 0)
            {
                if (doing != PurrNetworkAsk.Idle) from.NetworkIn(acted, incoming, incomingSize);
                incomingSize = 0;
            }
        }

        public void AfterFrame(PurrRunner from)
        {
            runner = from;
            for (var i = 0; i < ended.Count; i++)
            {
                var end = ended[i];
                if (end.match) from.NetworkFailed(end.serial, end.reason, end.message);
                else from.NetworkPeer(end.serial, end.peer, false);
            }
            ended.Clear();
            from.NetworkState(out var state);
            Flush(from, state.serial != acted);
            if (state.serial != acted) Follow(ref state);
            if (migrates && !named && up && doing == PurrNetworkAsk.Host) Name(from);
            Ask(from, ref state);
        }

        public void Stop(PurrRunner from)
        {
            Flush(from, true);
            ForgetIdentities();
            if (listening) SceneManager.sceneUnloaded -= SceneWent;
            if (manager != null && listening)
            {
                listening = false;
                if (told) Tell(false);
                manager.Unsubscribe<PurrMatchDatagram>(FromPlayer, true);
                manager.Unsubscribe<PurrMatchDatagram>(FromServer, false);
                manager.Unsubscribe<PurrMatchNews>(News, false);
                manager.Unsubscribe<PurrMatchNews>(Asked, true);
                manager.Unsubscribe<PurrMatchIdentities>(IdentitiesSaid, false);
                manager.Unsubscribe<PurrMatchObserve>(Observing, true);
                manager.onPlayerJoined -= Joined;
                manager.onPlayerLeft -= Left;
                manager.onServerConnectionState -= ServerState;
                manager.onClientConnectionState -= ClientState;
            }
            listening = false;
            HearTransport(null);
            Scenes(null);
            doing = PurrNetworkAsk.Idle;
            up = said = told = heard = false;
            moved = migrates = routes = named = moveStarted = moveClaimed = warnedNoRoutes = false;
            successor = 0;
            nameAt = moveAt = claimAt = 0;
            moveAddress = null;
            movePort = 0;
            claim = null;
            lastLocalPlayer = default;
            ended.Clear();
            players.Clear();
            acted = 0;
            runner = null;
        }

        // What PurrNet is on this machine now, and what follows of it for a match that is on its connection
        void Look()
        {
            var serves = manager.isServer && manager.serverState == ConnectionState.Connected;
            var joins = !manager.isServer && manager.isClient && manager.clientState == ConnectionState.Connected && !manager.localPlayer.isServer;
            if (serves != serving)
            {
                serving = serves;
                if (serves) Started(true);
                else
                {
                    Scenes(null);
                    players.Clear();
                    told = false;
                    named = false;
                    if (doing == PurrNetworkAsk.Host)
                    {
                        ended.Add(new End { serial = acted, match = true, reason = PurrDisconnect.Failed,
                                            message = "PurrNet's server stopped, and the match with it." });
                    }
                }
            }
            if (!serving || !Alone) aloneAt = -1;
            else if (aloneAt < 0) aloneAt = Time.frameCount;
            if (joins != joining)
            {
                joining = joins;
                if (joins) Started(false);
                else
                {
                    Scenes(null);
                    heard = false;
                    if (doing == PurrNetworkAsk.Join && (!moved || up))
                    {
                        var reason = PurrDisconnect.ServerLeft;
                        if (migrates && (hasClientDisconnect ? clientDisconnect == DisconnectReason.ClientRequest : stopsItself))
                            reason = PurrDisconnect.Left;
                        else if (migrates && hasClientDisconnect && clientDisconnect == DisconnectReason.Timeout)
                            reason = PurrDisconnect.TimedOut;
                        ended.Add(new End { serial = acted, match = true, reason = reason,
                                            message = "PurrNet's connection to the server ended, and the match with it." });
                    }
                    hasClientDisconnect = false;
                }
            }
            if (joins && manager.isLocalPlayerReady) lastLocalPlayer = manager.localPlayer;
            var ready = !moved || moveStarted;
            var now = ready && (doing == PurrNetworkAsk.Host ? (serving && (!moved || Alone || manager.isLocalPlayerReady)) : doing == PurrNetworkAsk.Join && joining);
            if (now && !up) up = true;
            else if (!now && up) up = said = false;
            // A server's players hear of its match as it takes them, and that it takes none as that ends
            var open = serving && doing == PurrNetworkAsk.Host && up;
            if (open != told && serving) Tell(open);
        }

        // PurrNet's modules are made anew at each start: the datagrams are dispatched as they arrive and sent in the
        // frame they are written in, where another broadcast waits for PurrNet's tick
        void Started(bool asServer)
        {
            if (manager.TryGetModule<BroadcastModule>(asServer, out var broadcasts)) broadcasts.RegisterImmediateType<PurrMatchDatagram>();
            var t = manager.rawTransport;
            if (t != null) channel = PurrMatchTransport.Pick(t);
            HearTransport(asServer ? null : t);
            threw = false;
            Scenes(manager.TryGetModule<ScenesModule>(asServer, out var module) ? module : null);
            if (!asServer)
            {
                // The server may have said it has a match before this was listening
                try
                {
                    manager.SendToServer(new PurrMatchNews { ask = true });
                }
                catch (Exception e)
                {
                    Debug.LogException(e, manager);
                }
                return;
            }
            players.Clear();
            var all = manager.players;
            for (var i = 0; i < all.Count; i++) Joined(all[i], false, true);
            RebindIdentities();
        }

        void HearTransport(ITransport raw)
        {
            if (ReferenceEquals(rawHeard, raw))
            {
                hasClientDisconnect = false;
                return;
            }
            if (rawHeard != null) rawHeard.onDisconnected -= ClientDisconnected;
            rawHeard = raw;
            hasClientDisconnect = false;
            if (rawHeard != null) rawHeard.onDisconnected += ClientDisconnected;
        }

        void ClientDisconnected(Connection who, DisconnectReason reason, bool asServer)
        {
            if (asServer || doing != PurrNetworkAsk.Join) return;
            hasClientDisconnect = true;
            clientDisconnect = reason;
        }

        void Tell(bool open)
        {
            told = open;
            try
            {
                manager.SendToAll(new PurrMatchNews { open = open });
            }
            catch (Exception e)
            {
                Debug.LogException(e, manager);
            }
        }

        void Say(PurrRunner from)
        {
            said = true;
            from.NetworkReliable(acted, PurrMatchTransport.Reliable(manager.transport, doing == PurrNetworkAsk.Host));
            if (doing == PurrNetworkAsk.Host)
            {
                from.NetworkAddress(acted, Place);
                return;
            }
            if (moved) from.NetworkAddress(acted, Place);
            from.NetworkPeer(acted, 0, true);
        }

        // What the match wrote goes out now. The last of it holds its goodbyes, which must arrive: PurrNet's connection
        // goes on after the match, and nobody is dropped for silence on it
        void IPurrNetworkFlushes.Flush(PurrRunner from) => Flush(from, false);

        void Flush(PurrRunner from, bool last)
        {
            var records = from.NetworkOut(out var size);
            if (manager == null || records == null || size == 0 || !up) return;
            try
            {
                Send(records, (int)size, last ? Channel.ReliableOrdered : channel);
            }
            catch (Exception e)
            {
                if (threw) return;
                threw = true;
                Debug.LogException(e, manager);
                Debug.LogError("Purr: PurrNet threw an exception while sending. This frame's match messages were lost.", manager);
            }
        }

        void Send(byte* records, int size, Channel on)
        {
            if (size > outgoing.Length) outgoing = new byte[Math.Max(size, outgoing.Length * 2)];
            fixed (byte* to = outgoing) Buffer.MemoryCopy(records, to, outgoing.Length, size);
            var hosting = doing == PurrNetworkAsk.Host;
            for (var at = 0; at + 8 <= size;)
            {
                var peer = BitConverter.ToUInt32(outgoing, at);
                var length = (long)BitConverter.ToUInt32(outgoing, at + 4);
                if (length <= 0 || length > size - at - 8) break;
                var data = new PurrMatchDatagram { bytes = outgoing, at = at + 8, size = (int)length };
                if (length > Longest) Dropped++;
                else if (!hosting || players.Contains(peer)) // (Nothing goes to a player that left in this frame)
                {
                    if (hosting) manager.Send(new PlayerID(peer, false), data, on);
                    else manager.SendToServer(data, on);
                    Sent++;
                    SentBytes += length;
                }
                at += 8 + (((int)length + 3) & ~3);
            }
        }

        // ---- PurrNet's scenes, which the match's are ----

        // PurrNet's scenes of this start, or none: its modules are made anew each time
        void Scenes(ScenesModule now)
        {
            if (scenes != null) scenes.onSceneLoaded -= SceneLoaded;
            scenes = now;
            scenesSaid = false;
            scenesHad.Clear();
            if (scenes != null) scenes.onSceneLoaded += SceneLoaded;
        }

        // What PurrNet had loaded before the game began: the scene its manager is in, and any its server loaded
        void SayScenes(PurrRunner from)
        {
            if (!from.running) return;
            scenesSaid = true;
            foreach (var pair in scenes.sceneStates) Came(from, pair.Value.scene);
        }

        void SceneLoaded(SceneID id, bool asServer)
        {
            if (runner == null || scenes == null || !scenesSaid || !scenes.TryGetSceneState(id, out var state)) return;
            Came(runner, state.scene);
        }

        void Came(PurrRunner from, Scene scene)
        {
            if (!scene.IsValid() || !scene.isLoaded) return;
            scenesHad.Add(scene);
            from.SceneCame(scene);
        }

        public bool Load(PurrRunner from, string path, out bool began)
        {
            began = false;
            if (manager == null || scenes == null) return false; // No connection: the scene is this machine's to load
            if (!serving) return true; // A client's server loads it with PurrNet, which has this machine load it
            var index = SceneUtility.GetBuildIndexByScenePath(path);
            if (index < 0)
            {
                if (scenesRefused.Add(path))
                {
                    Debug.LogError($"Purr: the match loaded {path}, which isn't in this build. Add it to File > Build Profiles > Scene List.", manager);
                }
                return true;
            }
            began = scenes.LoadSceneAsync(index, new PurrSceneSettings { mode = LoadSceneMode.Additive, physicsMode = LocalPhysicsMode.None, isPublic = true }) != null;
            return true;
        }

        public bool Unload(PurrRunner from, Scene scene, out bool began)
        {
            began = false;
            if (manager == null || scenes == null) return false;
            if (scene == manager.gameObject.scene || scene == manager.originalScene) return true; // PurrNet keeps its manager's
            if (!scenes.TryGetSceneID(scene, out _)) return false; // One PurrNet doesn't have is the runner's own
            if (!serving) return true; // The server unloads it with PurrNet, which has this machine unload it
            var loaded = 0;
            for (var i = 0; i < SceneManager.sceneCount; i++) loaded += SceneManager.GetSceneAt(i).isLoaded ? 1 : 0;
            if (loaded <= 1) return true; // Unity unloads no scene that is the only one
            scenesHad.Remove(scene);
            began = scenes.UnloadSceneAsync(scene) != null;
            return true;
        }

        public bool Unloaded(PurrRunner from, Scene scene)
        {
            if (manager == null || scenes == null || !serving) return false;
            if (scenes.TryGetSceneID(scene, out _)) return false; // PurrNet has it still: unloaded by hand
            return scenesHad.Remove(scene);
        }

        // ---- What the match asks, and what is asked of it ----

        void Follow(ref PurrEmbedNetwork state)
        {
            var wasMoved = moved;
            var wasDoing = doing;
            var wasUp = up;
            acted = state.serial;
            doing = (PurrNetworkAsk)state.ask;
            up = said = false;
            moved = state.moved != 0;
            migrates = state.migrates != 0;
            routes = named = moveStarted = moveClaimed = false;
            successor = 0;
            nameAt = moveAt = claimAt = 0;
            moveAddress = null;
            movePort = 0;
            claim = null;
            incomingSize = 0;
            if (doing == PurrNetworkAsk.Idle)
            {
                // A migration attempt timed out or was left before finishing: cancel any in-flight PurrNet connect/host
                if (wasMoved && !wasUp && manager != null)
                {
                    if (manager.clientState == ConnectionState.Connecting) manager.StopClient();
                    if (wasDoing == PurrNetworkAsk.Host && manager.serverState == ConnectionState.Connecting) manager.StopServer();
                }
                return;
            }
            if (moved)
            {
                if (!PurrMigrationPlace.Placed(state.Text, out moveAddress, out movePort))
                {
                    doing = PurrNetworkAsk.Idle;
                    moved = false;
                    ended.Add(new End { serial = acted, match = true, reason = PurrDisconnect.Failed,
                                        message = $"The match moved to another host, but this build can't read its address ('{state.Text}'). Every player needs the same build of the game." });
                    return;
                }
                if (doing == PurrNetworkAsk.Host) CheckRoutes();
                Move();
                return;
            }
            if (doing == PurrNetworkAsk.Host && !serving)
            {
                doing = PurrNetworkAsk.Idle;
                ended.Add(new End { serial = acted, match = true, reason = PurrDisconnect.Failed,
                                    message = "This machine isn't PurrNet's server. To host the match, start the NetworkManager with StartHost or StartServer." });
            }
            else if (doing == PurrNetworkAsk.Join && !joining)
            {
                doing = PurrNetworkAsk.Idle;
                ended.Add(new End { serial = acted, match = true, reason = PurrDisconnect.Failed,
                                    message = manager.isServer
                                        ? "This machine is PurrNet's server, so it can't join another match."
                                        : "PurrNet isn't connected to a server. To join the match, start the NetworkManager with StartClient." });
            }
            if (doing == PurrNetworkAsk.Host) CheckRoutes();
            if (doing != PurrNetworkAsk.Idle) up = true;
        }

        // ---- A match that changes hands (settings { hostMigration = true; }) ----
        //
        // While hosting, this names one of PurrNet's players and where its machine can take the match over
        // (NetworkPlace). When the server stops or leaves, the embed asks the named player to host at that place and
        // the others to join it (`moved`): this coordinates PurrNet's NetworkManager (StopClient, ClaimHostMigrationAsync
        // for PurrTransport, transport target update, StartHost / StartClient) while the simulation waits.

        void CheckRoutes()
        {
            var t = manager != null ? manager.transport : null;
            var net = manager != null ? (manager.rawTransport ?? (t != null ? t.transport : null)) : null;
            routes = t is PurrTransport || (net is IHostMigrationPeerEndpointTransport says && says.supportsPeerHostMigration);
            if (migrates && !routes && !warnedNoRoutes)
            {
                warnedNoRoutes = true;
                var name = t != null ? t.GetType().Name : "none";
                Debug.LogWarning($"Purr: host migration is on, but players can't reach each other through {name}, " +
                                 "so the match ends when its host leaves. Use UDP Transport or Purr Transport.", manager);
            }
        }

        // Hosting: names the first connected player whose machine others can reach and whom the match takes
        void Name(PurrRunner from)
        {
            if (!routes || manager == null) return;
            var now = Time.realtimeSinceStartup;
            if (now < nameAt) return;
            nameAt = now + 0.25f;
            var t = manager.transport;
            var net = manager.rawTransport ?? (t != null ? t.transport : null);
            PlayersManager playersModule = null;
            if (!(t is PurrTransport)) manager.TryGetModule(true, out playersModule);
            var all = manager.players;
            for (var i = 0; i < all.Count; i++)
            {
                var player = all[i];
                if (player.isBot || (manager.isClient && manager.localPlayer == player)) continue;
                var peer = (uint)player.id.value;
                if (!players.Contains(peer)) continue;
                string where;
                try
                {
                    where = Where(t, net, playersModule, player);
                }
                catch (Exception e)
                {
                    Debug.LogException(e, manager);
                    routes = false;
                    return;
                }
                if (where == null || !from.NetworkPlace(acted, peer, where)) continue;
                named = true;
                successor = peer;
                return;
            }
        }

        // Encodes how other players reach `player`'s machine once it hosts (same 1..28 char format as PurrMatchTransport)
        protected virtual string Where(GenericTransport t, ITransport net, PlayersManager playersModule, PlayerID player)
        {
            if (t is PurrTransport) return "r";
            if (playersModule == null || !(net is IHostMigrationPeerEndpointTransport says) || !says.supportsPeerHostMigration) return null;
            if (!playersModule.TryGetConnection(player, out var conn)) return null;
            if (!says.TryGetPeerMigrationEndpoint(conn, out var endpoint) || !endpoint.isValid) return null;
            var hostPort = t is UDPTransport udp ? udp.serverPort : (ushort)0;
            return PurrMigrationPlace.Place(endpoint.address, hostPort != 0 ? hostPort : endpoint.port);
        }

        // Coordinates PurrNet's NetworkManager handover during a `moved` asking: disconnects any leftover connection,
        // claims a PurrTransport relay room if hosting on one, configures the transport's target, and starts host or
        // client (retrying every 0.5 s while the match waits its 30 s migration window).
        void Move()
        {
            if (manager == null || !moved || up) return;
            var now = Time.realtimeSinceStartup;
            if (doing == PurrNetworkAsk.Host)
            {
                if (!moveStarted)
                {
                    if (manager.clientState == ConnectionState.Connected || manager.clientState == ConnectionState.Connecting)
                    {
                        manager.StopClient();
                        return;
                    }
                    if (manager.clientState != ConnectionState.Disconnected) return;
                    if (manager.transport is PurrTransport relay && !moveClaimed)
                    {
                        if (claim == null)
                        {
                            if (now >= claimAt) Claim(relay);
                            return;
                        }
                        if (!claim.IsCompleted) return;
                        var asked = claim;
                        claim = null;
                        if (asked.IsFaulted || asked.IsCanceled)
                        {
                            var why = asked.Exception != null ? asked.Exception.GetBaseException() : null;
                            if (why is RelayMigrationRejectedException refused && refused.code == "host_connected")
                            {
                                claimAt = now + 1f;
                                return;
                            }
                            doing = PurrNetworkAsk.Idle;
                            moved = false;
                            ended.Add(new End { serial = acted, match = true, reason = PurrDisconnect.Failed,
                                                message = $"The relay couldn't hand over the match's room ({relay.roomName}): {(why != null ? why.Message : "the request was cancelled")}" });
                            return;
                        }
                        moveClaimed = true;
                    }
                    if (now < moveAt) return;
                    try
                    {
                        ConfigureMigrationTarget(manager.transport, moveAddress, movePort, true);
                        moveStarted = true;
                        moveAt = now + 0.5f;
                        manager.StartHost();
                    }
                    catch (Exception e)
                    {
                        Debug.LogException(e, manager);
                        doing = PurrNetworkAsk.Idle;
                        moved = false;
                        ended.Add(new End { serial = acted, match = true, reason = PurrDisconnect.Failed,
                                            message = $"PurrNet's NetworkManager threw an exception while taking over the match: {e.Message}" });
                    }
                    return;
                }
                if (manager.serverState == ConnectionState.Disconnected && !manager.isServer)
                {
                    moveStarted = false;
                    moveAt = Math.Max(moveAt, now + 0.5f);
                }
                return;
            }
            if (doing != PurrNetworkAsk.Join) return;
            if (!moveStarted)
            {
                if (manager.isServer || manager.serverState != ConnectionState.Disconnected)
                {
                    if (manager.serverState == ConnectionState.Connected || manager.serverState == ConnectionState.Connecting) manager.StopServer();
                    return;
                }
                if (manager.clientState == ConnectionState.Connected || manager.clientState == ConnectionState.Connecting)
                {
                    manager.StopClient();
                    return;
                }
                if (manager.clientState != ConnectionState.Disconnected) return;
                if (now < moveAt) return;
                try
                {
                    ConfigureMigrationTarget(manager.transport, moveAddress, movePort, false);
                    moveStarted = true;
                    moveAt = now + 0.5f;
                    moveFrame = Time.frameCount;
                    manager.StartClient();
                }
                catch (Exception e)
                {
                    Debug.LogException(e, manager);
                    doing = PurrNetworkAsk.Idle;
                    moved = false;
                    ended.Add(new End { serial = acted, match = true, reason = PurrDisconnect.Failed,
                                        message = $"PurrNet's NetworkManager threw an exception while connecting to the match's new host: {e.Message}" });
                }
                return;
            }
            // StartClient is a coroutine that begins a frame later: until then the client says Disconnected still, which is
            // no failed attempt, and taken for one it was stopped as it connected, every time
            if (now < moveAt || Time.frameCount <= moveFrame + 2) return;
            if (manager.clientState == ConnectionState.Disconnected && !manager.isClient)
            {
                moveStarted = false;
                moveAt = Math.Max(moveAt, now + 0.5f);
            }
        }

        void Claim(PurrTransport relay)
        {
            claimAt = 0;
            var who = !lastLocalPlayer.isServer ? lastLocalPlayer : new PlayerID(runner != null ? (ulong)runner.status.player : 0ul, false);
            claim = relay.ClaimHostMigrationAsync(who);
        }

        // Updates the manager's transport target before StartHost / StartClient during host migration.
        protected virtual void ConfigureMigrationTarget(GenericTransport t, string address, ushort port, bool asHost)
        {
            if (t == null || t is PurrTransport) return;
            if (t is UDPTransport udp)
            {
                if (asHost)
                {
                    if (port != 0) udp.serverPort = port;
                    udp.address = "127.0.0.1";
                }
                else
                {
                    if (!string.IsNullOrEmpty(address)) udp.address = address;
                    if (port != 0) udp.serverPort = port;
                }
                return;
            }
            // Custom IHostMigrationPeerEndpointTransport (e.g. SteamTransport): set address/port if exposed
            if (!asHost && !string.IsNullOrEmpty(address)) SetTransportMember(t, "address", address);
            if (port != 0) SetTransportMember(t, "serverPort", port);
        }

        static void SetTransportMember<T>(GenericTransport t, string name, T value)
        {
            const System.Reflection.BindingFlags Flags = System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.Public;
            var type = t.GetType();
            var prop = type.GetProperty(name, Flags);
            if (prop != null && prop.CanWrite && prop.PropertyType == typeof(T))
            {
                prop.SetValue(t, value, null);
                return;
            }
            var field = type.GetField(name, Flags);
            if (field != null && !field.IsInitOnly && field.FieldType == typeof(T)) field.SetValue(t, value);
        }

        // A server's match takes players while the server runs; a client is in its server's match once the server
        // says it has one
        void Ask(PurrRunner from, ref PurrEmbedNetwork state)
        {
            if (moved && !up) return;
            var want = serving ? PurrNetworkAsk.Host : joining && heard ? PurrNetworkAsk.Join : PurrNetworkAsk.Idle;
            var now = Time.realtimeSinceStartup;
            if (want == PurrNetworkAsk.Idle || (PurrNetworkAsk)state.ask == want)
            {
                wanted = PurrNetworkAsk.Idle;
                // Its client started after the server, whose match runs with no player of this machine: it plays in it now
                if (!serving || !up || !from.unplayed || !manager.isLocalPlayerReady || now - playsAt < Patience) return;
                playsAt = now;
                from.Request(PurrRequest.Join, Place);
                return;
            }
            // The next match waits as the first does (Start), until it's known whether this machine plays in it
            if (want == PurrNetworkAsk.Host && from.state == PurrSessionState.Offline && !Unplayed && !manager.isLocalPlayerReady) return;
            if (wanted == want && now - wantedAt < Patience) return;
            wanted = want;
            wantedAt = now;
            // A server whose match ended (its server stopped, and started again) runs Main's match anew, and that
            // takes players at the next asking
            if (want == PurrNetworkAsk.Host && from.state == PurrSessionState.Offline)
            {
                from.Request(PurrRequest.Start, null, Unplayed ? PurrRunner.Unplayed : 0u);
                wantedAt = now - Patience + 0.1f;
            }
            else if (want == PurrNetworkAsk.Host) from.Request(PurrRequest.Open);
            else from.Request(PurrRequest.Join, Place);
        }

        // ---- What PurrNet says ----

        void Joined(PlayerID player, bool again, bool asServer)
        {
            if (!asServer || player.isBot) return;
            if (manager.isClient && manager.localPlayer == player)
            {
                ObserveAll(player); // The server's own player is the match's host, and sees what its server has
                return;
            }
            var peer = (uint)player.id.value;
            players.Add(peer);
            if (told)
            {
                try
                {
                    manager.Send(player, new PurrMatchNews { open = true });
                }
                catch (Exception e)
                {
                    Debug.LogException(e, manager);
                }
                SayIdentities(player);
            }
            if (doing == PurrNetworkAsk.Host && runner != null) runner.NetworkPeer(acted, peer, true);
        }

        void Left(PlayerID player, bool asServer)
        {
            if (!asServer) return;
            var peer = (uint)player.id.value;
            if (!players.Remove(peer)) return;
            if (named && peer == successor) named = false; // Another is named after this frame
            Unobserve(player);
            // Said after the frame that reads what arrived before it went, as a transport's connection is
            if (doing == PurrNetworkAsk.Host) ended.Add(new End { serial = acted, peer = peer });
        }

        // A player asks whether there is a match to join
        void Asked(PlayerID player, PurrMatchNews news, bool asServer)
        {
            if (!asServer || !news.ask || !told || !players.Contains((uint)player.id.value)) return;
            try
            {
                manager.Send(player, new PurrMatchNews { open = true });
            }
            catch (Exception e)
            {
                Debug.LogException(e, manager);
            }
            SayIdentities(player);
        }

        void News(PlayerID from, PurrMatchNews news, bool asServer)
        {
            if (asServer || news.ask) return;
            heard = news.open;
            if (!news.open && doing == PurrNetworkAsk.Join && !moved && !migrates)
            {
                ended.Add(new End { serial = acted, match = true, reason = PurrDisconnect.Ended,
                                    message = "The server's match ended." });
            }
        }

        void FromPlayer(PlayerID player, PurrMatchDatagram data, bool asServer)
        {
            if (!asServer) return;
            var peer = (uint)player.id.value;
            if (doing != PurrNetworkAsk.Host || !players.Contains(peer))
            {
                Dropped++;
                return;
            }
            Take(peer, ref data);
        }

        void FromServer(PlayerID player, PurrMatchDatagram data, bool asServer)
        {
            if (asServer) return;
            if (doing != PurrNetworkAsk.Join)
            {
                Dropped++;
                return;
            }
            Take(0, ref data);
        }

        // A record of the frame's batch: [u32 peer][u32 size][the datagram, padded to 4 bytes]
        void Take(uint peer, ref PurrMatchDatagram data)
        {
            if (data.bytes == null || data.size <= 0 || data.size > Longest)
            {
                Dropped++;
                return;
            }
            var padded = (data.size + 3) & ~3;
            if (incomingSize + 8 + padded > incoming.Length)
            {
                var bigger = new byte[Math.Max(incoming.Length * 2, incomingSize + 8 + padded)];
                Buffer.BlockCopy(incoming, 0, bigger, 0, incomingSize);
                incoming = bigger;
            }
            fixed (byte* to = &incoming[incomingSize])
            {
                *(uint*)to = peer;
                *(uint*)(to + 4) = (uint)data.size;
            }
            Buffer.BlockCopy(data.bytes, data.at, incoming, incomingSize + 8, data.size);
            for (var i = data.size; i < padded; i++) incoming[incomingSize + 8 + i] = 0;
            incomingSize += 8 + padded;
            Received++;
            ReceivedBytes += data.size;
        }
    }
}
