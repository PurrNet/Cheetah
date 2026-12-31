namespace PurrNet.Cheetah.Unity
{
    // What carries the game's matches in the place of Purr's own rooms and ports: Unity's side of purr/embed.h's
    // "The match's network from the other program". With one, Session.Open() opens the match on it and
    // Session.Join(text) joins through it; Session.Connect is as it was.
    //
    // PurrNet's transports are carried by PurrMatchTransport (Runtime/Transports, compiled where the project has
    // PurrNet's package), which a runner finds by itself. A game with a network of its own writes one of these
    // and sets PurrRunner.network, or puts it beside the runner as a component.
    //
    // The runner calls it on the main thread, around the game's frame. What it hands in and takes is by
    // PurrRunner's Network* methods, each named for the purr_embed_network_* function it calls.
    /// <summary>
    /// Carries matches over a network of your own. Set it as <see cref="PurrRunner.network"/>, or put it beside the
    /// runner as a component. PurrNet's transports need none: a runner finds them by itself.
    /// </summary>
    public interface IPurrNetwork
    {
        /// <summary>
        /// The largest datagram it carries in one unreliable message, in bytes. 0 means 1,200 or more. A match needs
        /// 800.
        /// </summary>
        int Datagram { get; }

        /// <summary>
        /// Called before the game's frame. Hand in what arrived since the last one with <c>NetworkIn</c>, and say with
        /// <c>NetworkPeer</c> that a connection was made.
        /// </summary>
        void BeforeFrame(PurrRunner runner);

        // After it: say which connections ended (NetworkPeer, NetworkFailed), send what the match wrote
        // (NetworkOut) on the network as it is, then read what the match asks now (NetworkState) and, where its
        // serial is another than the last acted on, stop what there was and start what it says.
        //
        // Where the game's matches change hands when their host leaves (the state's `migrates`), a host also
        // names who takes its match over and where (NetworkPlace), whenever that changes. A state with `moved` is
        // of such a match on a machine its host named or told: Host listens where `text` says and gives its
        // address (NetworkAddress), which is its word that it listens; Join reaches the machine `text` says, and
        // says the connection is made (NetworkPeer), within 30 seconds. A network that names nobody loses
        // nothing: its matches end with their hosts, as where they don't change hands.
        /// <summary>
        /// Called after the game's frame. Say which connections ended, send what <c>NetworkOut</c> gives, then do what
        /// <c>NetworkState</c> asks.
        /// </summary>
        void AfterFrame(PurrRunner runner);

        /// <summary>Called when the game ends. Send what <c>NetworkOut</c> still has, then stop.</summary>
        void Stop(PurrRunner runner);
    }

    // A network that watches its connections and says each one it loses, as PurrNet's transports do: a match on it drops
    // nobody for silence, and the network's own timeout decides (purr_embed_network_says_lost). It sends a match's last
    // batch reliably, as its connection may go on after the match, and a goodbye lost there is a player who never leaves.
    internal interface IPurrNetworkSaysLost : IPurrNetwork
    {
    }

    // A network that can send what the match wrote after its frame: packets the game's scripts sent (Session.SendPacket),
    // which run after the runner's Update. Called in the runner's LateUpdate, only where one was sent.
    internal interface IPurrNetworkFlushes : IPurrNetwork
    {
        void Flush(PurrRunner runner);
    }

    // A network that also says when the game starts, and how: PurrNet's connection, on which a machine has no match
    // before it is a server or a client its server let in. A runner whose network is one waits, with no game
    // running (PurrRunner.waiting), and asks each frame.
    /// <summary>
    /// A network that also decides when the game starts, and how. The runner waits until <see cref="Start"/> says
    /// something.
    /// </summary>
    public interface IPurrNetworkStart
    {
        // null while nothing starts; else what the game starts with, as the runner's Arguments say it: "--host"
        // for this machine's own match that takes players, "--host --no-player" for one it runs without playing in it,
        // "--join <text>" for another's, "--start" to play alone. "" starts the game in no match.
        // Asked on the main thread, each frame while the runner waits and once as the game is made.
        /// <summary>
        /// Null while nothing starts. Else what the game starts with: <c>--host</c>, <c>--host --no-player</c>,
        /// <c>--join</c> and a code, <c>--start</c> to play alone, or <c>""</c> to start in no match.
        /// </summary>
        string Start { get; }
    }

    // A network whose own settings name a host to join, as PurrNet's transports do: where the runner's Start Client Flags
    // have a game join by itself. Null where it names none.
    internal interface IPurrNetworkJoins : IPurrNetwork
    {
        string JoinsAt { get; }
    }

    // A network whose matches may be joined by a name the game chooses, as Purr Transport's rooms are: Session.Open's code
    // is then what the state it hosts by says as `text` (purr_embed_network_takes_codes). Asked each frame, as the
    // transport may be another. A name another match has is NetworkFailed's with Denied, and the match goes on closed.
    internal interface IPurrNetworkTakesCodes : IPurrNetwork
    {
        bool TakesCodes { get; }
    }

    // Explicit opt-in before the embed starts. A server packet or a room name cannot select it.
    internal interface IConsensusNetwork : IPurrNetwork, IPurrNetworkStart
    {
        void Applied(PurrRunner runner, in PurrEmbedStatus status);
        // The project its room is of, "" for none, and whether its balancer is a test's on this machine
        string Project { get; }
        bool Local { get; }
        // Whether what Start says is a room this machine opens: it starts in the scenes loaded here
        bool Opens { get; }
    }

    // A network that loads Unity's scenes too: PurrNet's scene module, which numbers each scene for the networked
    // objects in it and has a server's players load what the server did. A runner whose network is one loads and
    // unloads none of the match's scenes itself while that network says they are its own, and is told of each scene
    // the network has loaded (PurrRunner.SceneCame).
    /// <summary>A network that also loads and unloads the match's scenes.</summary>
    public interface IPurrNetworkScenes
    {
        // The match has the scene at `path` and no open scene shows it. True: the network sees to it. `began`: it
        // began loading it on this machine now, and the scene shows the match's as Unity says it loaded; without,
        // the server's network loads it and this machine's is told, or it can't be loaded and the Console says why.
        // False: the runner loads it, as with no such network.
        /// <summary>
        /// Called when the match has a scene that isn't open here. True if the network sees to it, and <paramref
        /// name="began"/> says whether it's loading here now. False lets the runner load it.
        /// </summary>
        bool Load(PurrRunner runner, string path, out bool began);

        // The match's scene went, and `scene` showed it. True: the network sees to it. `began`: it began unloading
        // it here now; without, it stays (the server's network unloads it and this machine's is told, or it is one
        // the network keeps), and shows the next of the match's scenes that is this one. False: the runner unloads it.
        /// <summary>
        /// Called when a scene left the match. True if the network sees to it, and <paramref name="began"/> says
        /// whether it's unloading here now. False lets the runner unload it.
        /// </summary>
        bool Unload(PurrRunner runner, UnityEngine.SceneManagement.Scene scene, out bool began);

        // `scene`, which showed one of the match's, was unloaded and the runner didn't ask. True: the network did,
        // on the machine that runs the match, and the match has that scene no more (UnityEngine.CloseScene). False:
        // the match still has it, and it is loaded again.
        /// <summary>
        /// Called when a scene of the match was unloaded and the runner didn't ask. True if the network did it, which
        /// takes it out of the match. False loads it again.
        /// </summary>
        bool Unloaded(PurrRunner runner, UnityEngine.SceneManagement.Scene scene);
    }

    // A network whose messages another script reads, later in the frame than the runner's: PurrNet's NetworkManager.
    // Called as the runner's frame begins, with nothing of it done yet, so what arrived is in this frame's BeforeFrame
    // and not the next one's. The game's own handlers run from here as from any script, and may end the runner.
    /// <summary>A network whose messages are read by another script, later in the frame than the runner.</summary>
    public interface IPurrNetworkReceive
    {
        /// <summary>Called when the runner's frame begins. Read what arrived, so this frame has it.</summary>
        void Receive();
    }

    // A network with players of its own: PurrNet's connection, whose PlayerID each player of the match is in plain C#
    // (PurrRunner.PlayerOf), by the number the network gave as the player was let in. On a network that is none
    // (a match played alone, a transport by itself) a player's PurrNet id is its place in the match.
    /// <summary>
    /// A network with players of its own. A player's <see cref="PlayerID"/> then has the number that network gave them.
    /// </summary>
    public interface IPurrNetworkPlayers
    {
    }

    // A network with objects of its own on the GameObjects that show the match's entities: PurrNet's
    // NetworkIdentity components, which that network spawns for the entity's GameObject and despawns as it lets it
    // go. Called as a GameObject starts and stops showing an entity, never each frame.
    /// <summary>A network with objects of its own on the GameObjects that show the match's entities.</summary>
    public interface IPurrNetworkViews
    {
        /// <summary>Called when a GameObject starts to show an entity of the match.</summary>
        void Bound(PurrRunner runner, PurrEntity view);

        /// <summary>
        /// Called when a GameObject stops showing an entity, before it goes back to a pool or is destroyed. Also when
        /// the game ends.
        /// </summary>
        void Unbound(PurrRunner runner, PurrEntity view);
    }
}
