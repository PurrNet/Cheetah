// A development build has what is [Dev], as PurrPostProcessor and PurrPlayerBuild.IsDevelopment say it: one made with
// Unity's Development Build ticked. Unity 7's box changes no C#: there it's one of the Debug Managed Code Variant.
// The console's panel also needs Unity 7's UIElementsControls module (PurrRunner.Console.cs).
#pragma warning disable UAC0009
#if UNITY_EDITOR || DEVELOPMENT_BUILD || (UNITY_7000_0_OR_NEWER && DEBUG)
#define PURR_DEVELOPMENT
#endif
#if PURR_DEVELOPMENT && (!UNITY_7000_0_OR_NEWER || PURR_UI_CONTROLS)
#define PURR_HAS_CONSOLE_PANEL
#endif
#pragma warning restore UAC0009

using System;
using System.Collections.Generic;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Text;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // Which GameObject shows an entity: the first rule whose `match` is the
    // entity's prefab (its Purr name) or a component it has. A rule naming a
    // component shows this machine's local entities that have it too.
    /// <summary>
    /// Which GameObject shows an entity: the first rule whose <c>match</c> is the entity's prefab or a component it
    /// has.
    /// </summary>
    [Serializable]
    public sealed class PurrViewRule
    {
        /// <summary>
        /// The name of a prefab or component, like <c>Combat.Health</c>. The rule is for every entity that has it, this
        /// machine's local ones too.
        /// </summary>
        [Tooltip("Name of a prefab or component (like Combat.Health). Applies to every entity that has it.")]
        public string match;

        /// <summary>What shows the entity.</summary>
        public GameObject prefab;
    }

    /// <summary>A prefab the game spawns, by its GUID. The editor fills these in when it builds the scene.</summary>
    [Serializable]
    public sealed class PurrPrefabLink
    {
        /// <summary>The prefab's GUID.</summary>
        public string guid;

        /// <summary>The prefab.</summary>
        public GameObject prefab;
    }

    /// <summary>
    /// Makes and releases the GameObjects that show entities, in place of <c>Instantiate</c> and <c>Destroy</c>. Write
    /// one to use your own pool, and set it with <see cref="PurrRunner.spawner"/>.
    /// </summary>
    public interface IPurrSpawner
    {
        /// <summary>Makes the GameObject for an entity that shows through <paramref name="prefab"/>.</summary>
        GameObject Make(GameObject prefab);

        /// <summary>
        /// Takes back what <c>Make</c> gave for <paramref name="prefab"/>, once nothing shows through it.
        /// </summary>
        void Release(GameObject prefab, GameObject made);
    }

    /// <summary>Where the runner records a match, so you can pause, rewind and replay it.</summary>
    public enum PurrTimeTravel
    {
        /// <summary>Nowhere.</summary>
        Off,

        /// <summary>In the editor's Play mode.</summary>
        Editor,

        /// <summary>
        /// In the editor and in built games, so a tester can send you a recording with their bug report.
        /// </summary>
        EditorAndPlayers,
    }

    // Runs the game: one Purr frame in each of Unity's, with Unity's input,
    // then shows the entities the frame's view packet has. An entity of a
    // Unity prefab or scene (made with PurrEntity) shows through its own
    // GameObject: a scene's, or one of an instance of its prefab, made for its
    // prefab's root entity. Any other shows through a GameObject of the first
    // view rule that matches it, and so does each of this machine's local
    // entities that has a component a rule names (PurrEntity.local).
    /// <summary>
    /// Runs the match on this machine and shows its entities as GameObjects. Play adds one by itself to a scene with a
    /// simulated script. Put one in the scene to change its settings.
    /// </summary>
    [DefaultExecutionOrder(-10000)]
    [DisallowMultipleComponent]
    [Icon(PurrIcon.Purr)]
    [HelpURL("https://purrnet.dev/docs/cheetah/multiplayer/where-a-match-is-played")]
    public sealed unsafe partial class PurrRunner : MonoBehaviour
    {
        /// <summary>
        /// Where this game starts the match's server by itself. With <see cref="startClientFlags"/> too, it hosts and
        /// plays. A NetworkManager in the scene has its own flags, and these aren't used.
        /// </summary>
        [Tooltip("Where this game starts the match's server by itself, as a NetworkManager's Start Server Flags. With the Start Client Flags too it hosts: it runs the match and plays in it. Without them it runs the match with no player of its own. Anywhere neither flag names, no match starts until your game calls Session. A NetworkManager in the scene has its own flags, and these aren't used.")]
        public PurrStartFlags startServerFlags;

        /// <summary>
        /// Where this game joins the match by itself. In Single Player and Consensus nobody hosts, so either flag
        /// starts the match.
        /// </summary>
        [Tooltip("Where this game joins the match by itself as it starts, as a NetworkManager's Start Client Flags. In Single Player and Consensus nobody hosts, so either flag starts the match.")]
        public PurrStartFlags startClientFlags;

        // A match others meet in with nothing set up: a player's own, or a Consensus room's
        bool Meets => networkNow == null && (hosting == PurrHostingMode.PlayerHosted || hosting == PurrHostingMode.Consensus);

        // Whether the start flags start any game, which then meet in the test room (TestRoom)
        internal bool HasTestRoom => Meets && (startServerFlags | startClientFlags) != PurrStartFlags.None;

        // Whether opening the match takes the test room: where the start flags host, in a Consensus game where they
        // join too (whoever comes first makes the room), and in the editor where they say anything, for its Host button.
        internal bool OpensTestRoom => Meets && (PurrStartContext.Has(startServerFlags)
            || (PurrStartContext.Has(startClientFlags) && (Application.isEditor || hosting == PurrHostingMode.Consensus)));

        // Whether joining goes to the test room: not where a game on this computer hosts, which is joined directly,
        // with no relay. An address set from code is where it says.
        internal bool JoinsTestRoom => HasTestRoom && IsHere(address) && !HostsHere(port);

        internal static bool IsHere(string where) => string.IsNullOrWhiteSpace(where) || where.Trim() == "127.0.0.1" || where.Trim() == "localhost";

        // Whether something on this computer listens on the UDP port: a port nobody has answers a byte with an error
        internal static bool HostsHere(ushort port)
        {
#if UNITY_WEBGL && !UNITY_EDITOR
            return false;
#else
            try
            {
                using var socket = new System.Net.Sockets.Socket(System.Net.Sockets.AddressFamily.InterNetwork, System.Net.Sockets.SocketType.Dgram, System.Net.Sockets.ProtocolType.Udp);
                socket.Connect(System.Net.IPAddress.Loopback, port);
                socket.Blocking = false;
                socket.Send(new byte[1]);
                // Until there's an answer or an error. What it returns isn't asked: on Linux, Unity 7's says no to an error
                socket.Poll(100000, System.Net.Sockets.SelectMode.SelectRead);
                socket.Receive(new byte[16]);
                return true;
            }
            catch (System.Net.Sockets.SocketException e)
            {
                return e.SocketErrorCode == System.Net.Sockets.SocketError.WouldBlock; // It took the byte and says nothing
            }
#endif
        }

        /// <summary>The address a game that joins by itself connects to. <c>127.0.0.1</c> is this computer.</summary>
        [Tooltip("Address of the server or host, for a game that joins by itself. 127.0.0.1 is this computer.")]
        public string address = "127.0.0.1";

        /// <summary>
        /// The port a game that hosts by itself listens on, and one that joins by itself connects to.
        /// </summary>
        [Tooltip("The port a game that hosts by itself listens on, and one that joins by itself connects to.")]
        public ushort port = 5000;

        /// <summary>
        /// Command line options, like <c>--host 5000</c> or <c>--join CODE</c>. One that starts, hosts or joins a match
        /// is used instead of the start flags.
        /// </summary>
        [Tooltip("Command line options: --start, --host [port], --no-player, --join <code>, --connect <address>, --seed <n>, --data-dir <folder>, --stats. One that starts, hosts or joins a match is used instead of the start flags.")]
        public string arguments = "";

        /// <summary>The address of another relay. Leave it empty to use Purr's.</summary>
        [Tooltip("Address of another relay. Leave empty to use Purr's.")]
        public string relay = "";

        /// <summary>Who runs the match. Applies when the game starts.</summary>
        [Tooltip("Who runs the match. Single Player: this game alone, with no network. Consensus: no player hosts, so the match goes on when any of them leaves. Player Hosted: the player who opens it. Dedicated Server: a server you deploy, which players join. Applies when the game starts.")]
        public PurrHostingMode hostingMode;

        /// <summary>
        /// The PurrLay region for new Consensus rooms, like <c>france</c>. Leave it empty for the region that answers
        /// first.
        /// </summary>
        [Tooltip("PurrLay region for new Consensus rooms, such as france. Leave empty for the region that answers first. Joining always uses the room's own region.")]
        public string region = "";

        /// <summary>
        /// The PurrNet project's public key, for matches on PurrLay without a PurrNet transport. Leave it empty to use
        /// the project's linked key.
        /// </summary>
        [Tooltip("PurrNet project public key for matches on PurrLay that don't use a PurrNet transport. Leave empty to use the project's linked key. Without either, Consensus rooms work only in the editor and in a web build published to a temporary link.")]
        public string projectKey = "";

        /// <summary>
        /// Keeps the GameObject of a removed entity, inactive, and reuses it for the next one from the same prefab.
        /// </summary>
        [Tooltip("Keep the GameObject of a removed entity, inactive, and reuse it for the next one from the same prefab. Reset Animators, particles and similar in OnDisable or OnEnable.")]
        public bool pool = true;

        /// <summary>Keeps the game running when its window loses focus.</summary>
        [Tooltip("Keep the game running when its window loses focus. If the host's game stops, the match stops for every player.")]
        public bool runInBackground = true;

        /// <summary>
        /// Reads every component, singleton and event from the match each frame, not only the ones your scripts use.
        /// </summary>
        [Tooltip("Read every component, singleton and event from the match each frame. When off, only the ones your scripts use are read.")]
        public bool readEverything;

        /// <summary>Where matches this machine runs are recorded, so you can pause, rewind and replay them.</summary>
        [Tooltip("Record matches this machine runs, so you can pause, rewind and replay them in Tools > PurrNet Cheetah > Time Travel.")]
        public PurrTimeTravel timeTravel = PurrTimeTravel.Editor;

        /// <summary>
        /// How many seconds of recent ticks to keep ready. Older ticks are replayed from the recording.
        /// </summary>
        [Tooltip("Seconds of recent ticks to keep ready. Older ticks are replayed from the recording.")]
        [Min(0.1f)]
        public float keepSeconds = 10f;

        /// <summary>
        /// How softly objects move to their right place after a wrong prediction. 1 adapts to the player's ping, 0
        /// jumps right away. Changes only what this machine shows.
        /// </summary>
        [Tooltip("How softly objects move to their right place after a wrong prediction. 1 adapts to the player's ping, 2 takes twice as long, 0 jumps at once. Changes only what this machine shows.")]
        [Range(0f, 4f)]
        public float correctionSmoothing = 1f;

        /// <summary>
        /// Runs the simulation on its own thread, so a slow tick doesn't hold up the frame. What you see is one frame
        /// later. Has no effect on the web.
        /// </summary>
        [Tooltip("Run the simulation on its own thread, so a slow tick doesn't hold up the frame. What you see is one frame later, or more while ticks are slow. Has no effect on the web.")]
        public bool separateThread;

        float smoothingApplied; // What the embed has, which is 1 as it starts

        /// <summary>
        /// Makes and releases the GameObjects that show entities. Null uses <c>Instantiate</c> and <c>Destroy</c>, or
        /// the pool.
        /// </summary>
        public IPurrSpawner spawner { get; set; }

        /// <summary>
        /// Which GameObject shows an entity that has no prefab of its own. The first rule that matches is used.
        /// </summary>
        public List<PurrViewRule> views = new List<PurrViewRule>();

        /// <summary>The prefabs the game spawns. The editor fills them in.</summary>
        [HideInInspector] public List<PurrPrefabLink> prefabs = new List<PurrPrefabLink>();

        /// <summary>The runner of the open scenes, or null.</summary>
        public static PurrRunner current { get; private set; }
        static bool checkBuildRequested;

        // Called by the editor when a build finishes while a match plays, so the embed picks up the new library on the
        // very next frame instead of waiting for its tenth-of-a-second poll.
        internal static void CheckBuild()
        {
            if (current != null) checkBuildRequested = true;
        }

#if UNITY_EDITOR
        internal static Action<PurrRunner> StepEnded; // separateThread: between a step and the next (Editor/PurrMatchEdits.cs)

        // Edits shared with everyone in its match (purr/embed.h), for the editor's tool (Editor/PurrMatchEdits.cs): a
        // line the match says, null for nothing more this frame, and while a step runs (separateThread)...
        internal string EditsNext()
        {
            var line = library == null || embed == IntPtr.Zero ? null : library.EditsNext(embed);
            if (line == null) return null;
            var length = 0;
            while (line[length] != 0) length++;
            return Encoding.UTF8.GetString(line, length);
        }

        // ...and one the tool answered: false where it's the editor's to do
        internal bool EditsTake(string line)
        {
            if (library == null || embed == IntPtr.Zero) return false;
            fixed (byte* text = Encoding.UTF8.GetBytes(line + "\0")) return library.EditsTake(embed, text) != 0;
        }
#endif

        /// <summary>Turns the desync check on or off. It runs each tick twice and compares the results.</summary>
        public void SetDesyncCheck(bool on)
        {
            if (library != null && embed != IntPtr.Zero) library.DesyncCheck(embed, on ? (byte)1 : (byte)0);
        }

        // What the game's own classes on an entity's GameObject are told, through PurrNet.Cheetah.Runtime.CSharp
        // (PurrIdentities): this assembly doesn't reference the API a simulated class derives from. Each but the
        // last is called only as something changes, never each frame.
        internal static Action<PurrEntity> ViewBound;   // A GameObject shows an entity from now on (its Entity is set)
        internal static Action<PurrEntity> ViewUnbound; // ...and no more
        internal static Action<PurrEntity> ViewDestroyed; // ...or it is destroyed for showing none, and isn't told so
        internal static Action<PurrRunner> SchemaBound; // The running game's types are numbered, or numbered anew
        internal static Action<PurrRunner> Stopped;     // The game ended
        internal static Action<PurrRunner> PacketMoved; // The packet in hand is another one or written again, or a view of it was lost
        // Each frame, once the frame's entities have their GameObjects, each where it is, and before one made this
        // frame wakes: where the classes' fields plain C# reads are stored, so every Awake, OnEnable and Update of
        // the frame reads this frame's values
        internal static Action<PurrRunner> ViewsPlaced;
        // Each frame, once the frame's entities' GameObjects are where they are: the bones of each object with a
        // PurrAnimator set to the pose this machine worked out of what the match plays (PurrAnimatorsShown)
        internal static Action<PurrRunner> AnimatorsPlaced;
        // ...and once those made or turned on this frame are awake, their bones too and everyone's sprites, colours and lights
        internal static Action<PurrRunner> AnimatorsAwake;
        internal static bool ShowsUnseen; // Those are shown where nothing is on a screen too (tests have none)
        // ...and each PurrWheelCollider's Wheel Mesh where the match's wheel is (PurrWheelsShown)
        internal static Action<PurrRunner> WheelsPlaced;
        // Each frame, once every [View] and the frame's other plain C# views ran (ViewsShown): where what they asked of
        // the game for the same frame is given to it, and the game's [Embed] views run on it (LateViews). The
        // PurrAnimators' IK goals of a [View] (PurrAnimatorsShown.Late); with none set it returns at once.
        internal static Action<PurrRunner> AfterViews;
        // What carries the matches of a runner that was given no network and has none beside it:
        // PurrNet.Cheetah.Transports says, where the project has PurrNet's package (a transport in the scene)
        internal static Func<PurrRunner, IPurrNetwork> FindNetwork;
        // ...and the transport that would, with no NetworkManager's, for the Inspector before Play: null for none
        internal static Func<PurrRunner, Component> FindTransport;
        // Project-wide PurrLay project key from Project Settings (Editor/PurrSettings.cs), when no explicit key is set
        internal static Func<string> FindProjectKey;
        // ...and its hosting mode and region (Editor/PurrSettings.cs), for a runner that sets none
        internal static Func<(PurrHostingMode mode, string region)> FindHosting;
        // ...and the key that opens the dev console (Editor/PurrProjectSettings.cs)
        internal static Func<KeyCode> FindConsoleKey;
        // Editor desync-check toggle from Project Settings (Editor/PurrSettings.cs): re-runs every tick to catch nondeterminism
        internal static Func<bool> FindDesyncCheck;
        // In the editor (Editor/PurrBuild.cs): where a game's Debug.Log line was said, from the Purr file and line it
        // was compiled at, as the Console links it: the C# line that wrote lowered Purr, by its map, or the Purr's own,
        // with the project's path of the file. False where it is in no file of the project's.
        internal delegate bool SourceFinder(string purr, int purrLine, out string file, out int line);
        internal static SourceFinder FindSource;
        // Each frame before the game's own, with the last frame's packet in hand: where the [Local] fields plain C#
        // wrote since are written into the simulation (LocalBegin, LocalSend), so the frame's views run with them.
        // With nothing written it returns at once.
        internal static Action<PurrRunner> BeforeFrame;

        // Each frame, once Unity's keyboard, mouse, gamepad and touches are read into what Purr's devices say: the
        // game's own input on top (an on-screen stick, a bot, a replay, a test), as a window's devices would say it.
        /// <summary>What <see cref="editInput"/> calls with this machine's input, to change it.</summary>
        public delegate void InputEdit(ref PurrEmbedInput input);

        /// <summary>
        /// Called each frame once the keyboard, mouse, gamepad and touches are read. Change the input here for an
        /// on-screen stick, a bot or a test.
        /// </summary>
        public event InputEdit editInput;

        /// <summary>What this frame shows of the match, as the game wrote it.</summary>
        public PurrPacket packet { get; } = new PurrPacket();

        /// <summary>The types of the running game, or null when none runs.</summary>
        public PurrSchema schema { get; private set; }

        /// <summary>Everything the game says about its session this frame.</summary>
        public PurrEmbedStatus status => statusNow;

        internal uint LocalPlayer => statusNow.player; // ...this machine's place in the match alone (0 for none)

        /// <summary>Whether a game is running.</summary>
        public bool running => embed != IntPtr.Zero;

        /// <summary>Whether this machine is in a match.</summary>
        public PurrSessionState state => (PurrSessionState)statusNow.state;

        /// <summary>
        /// Round trip to the machine that runs the match, in milliseconds. In a Consensus room, to its relay. 0 on the
        /// host, in a match played alone and outside a match.
        /// </summary>
        public int ping => state == PurrSessionState.Connected && statusNow.server == 0 ? (int)statusNow.pingMs : 0;

        /// <summary>The PurrLay project key the running game uses, or <c>""</c> for none.</summary>
        public string effectiveProjectKey { get; private set; } = "";

        /// <summary>The code others join the match with, or <c>""</c>.</summary>
        public string room
        {
            get
            {
                fixed (byte* room = statusNow.room) return roomText.Of(room, 64);
            }
        }

        /// <summary>
        /// Where the match's Consensus room is, like "france", for everyone in it. "" in any other match, and in none. After
        /// a join it can take a moment to be known. <see cref="region"/> is the setting for where new rooms open.
        /// </summary>
        public string roomRegion
        {
            get
            {
                fixed (byte* region = statusNow.region) return regionText.Of(region, 64);
            }
        }

        // The status's text as strings, made again only as the bytes change
        internal struct StatusText
        {
            byte[] bytes;
            int length;
            string text;

            public string Of(byte* from, int capacity)
            {
                var n = 0;
                while (n < capacity && from[n] != 0) n++;
                if (text != null && n == length)
                {
                    var same = true;
                    for (var i = 0; i < n && same; i++) same = bytes[i] == from[i];
                    if (same) return text;
                }
                bytes ??= new byte[capacity];
                for (var i = 0; i < n; i++) bytes[i] = from[i];
                length = n;
                return text = Encoding.UTF8.GetString(from, n);
            }
        }

        StatusText roomText, regionText, messageText;

        // The game asked to quit (Application.Quit). Without a handler, play mode ends in the editor and the
        // player quits (UnityEngine.Application.Quit); with one, the handler decides, and the game runs on until
        // the runner is destroyed.
        /// <summary>
        /// Called when the match's code calls <c>Application.Quit</c>. Without a handler, the game quits, or Play mode
        /// ends. With one, the handler decides.
        /// </summary>
        public event Action quitAsked;

        /// <summary>
        /// Why the last match ended, like a kick's message, or how the host's build differs from this one. In a match,
        /// why others can't join it.
        /// </summary>
        public string message
        {
            get
            {
                if (waitingNow && !string.IsNullOrEmpty(turnedAway)) return turnedAway;
                fixed (byte* message = statusNow.message) return messageText.Of(message, 256);
            }
        }

        PurrLibrary library;
        IntPtr embed;
        PurrEmbedInput input;
        int readFrame = -1; // Unity's frame its devices were last read in
        PurrEmbedStatus statusNow;
        bool schemaWarned;
        bool quitHeard;

        readonly Dictionary<PurrEntityId, PurrEntity> shown = new Dictionary<PurrEntityId, PurrEntity>();
        // ...and this machine's local entities a view rule shows, whose handles are the local world's, a namespace of
        // their own (one may be a match entity's too)
        readonly Dictionary<PurrEntityId, PurrEntity> shownLocal = new Dictionary<PurrEntityId, PurrEntity>();
        readonly List<PurrEntityId> gone = new List<PurrEntityId>();
        PurrEntity[] byRow = Array.Empty<PurrEntity>();

        // Where each type's rows are: rows[type][entity] is the entity's row in that type's section, or -1, as of
        // frame rowsAt[type]; made of the section with the packet's stamp rowsStamp[type], among rowsCount[type]
        // entities
        int[][] rows = Array.Empty<int[]>();
        int[] rowsAt = Array.Empty<int>(), rowsCount = Array.Empty<int>();
        uint[] rowsStamp = Array.Empty<uint>();
        bool[] rowsLocal = Array.Empty<bool>(); // Whether each type is a component's local fields
        int frames;
        int packetSerial; // Moves with each packet read, the frame's and the same frame's written again
        // Held while a reader turns the packet's bytes into C#'s values (PurrValue's Read and ReadLocal, a ReadLive): it
        // holds pointers into the packet, which a packet written again would leave in memory it no longer owns. The
        // packet in hand isn't written again then (Reread): a type asked for meanwhile (RowOf, Get, Read) is read from
        // the next frame's (Ask). Nothing a reader calls can move the packet under it.
        internal int Reading;
        bool Held => Reading > 0 || stepping; // ...nor while the next is on its way (separateThread)
        int borrowed;
        bool disableAfterRead;

        // A span can be on the stack even if its callback disables or destroys this runner.
        // Keep the native packet alive until the outermost callback unwinds.
        internal void BorrowRows()
        {
            borrowed++;
            Reading++;
        }

        internal void ReturnRows()
        {
            Reading--;
            if (--borrowed == 0 && disableAfterRead)
            {
                disableAfterRead = false;
                OnDisable();
            }
        }
        // The frame's events are heard, from ViewsLeaving to Show's end, from the packet as that began: one written
        // again meanwhile (a handler's first GetComponent of a type) is copied first, once a frame, and the events are
        // heard from the copy (HeardPacket), their records, places, values, text and lists as they were. What else
        // reads the packet reads the one written again, so a handler's first read of a type has it at once.
        bool inHearing; // In the frame's hearing
        bool heardKept; // ...and the packet was written again in it: its events are heard from the copy
        readonly PurrPacket heardCopy = new PurrPacket();
        IntPtr heardBytes; // The copy's bytes, kept from frame to frame, freed as the game ends
        int heardRoom;
        internal PurrPacket HeardPacket => heardKept ? heardCopy : packet;

        // What Unity reads of the match, which is all the game's frame puts in its packet (purr_embed_view_want): a bit
        // for each of the schema's types. A component is read once one of it is enabled on a GameObject (unless the
        // only ones there are disabled), a view rule names it or a script asked; a singleton once a script asked; an
        // event while something hears it;
        // Purr's Transform and UnityEngine.Source always, as the runner places and finds GameObjects by them. As many
        // words again after them say which of this machine's local entities the packet carries: those that have a
        // component a view rule names, which is all that shows one.
        ulong[] reads = Array.Empty<ulong>();     // What the embed was last told
        ulong[] readsNext = Array.Empty<ulong>(); // ...and where the next is worked out
        ulong[] sent = Array.Empty<ulong>();      // What the packet in hand was written with
        bool readsSaid;      // `reads` was said, of the build running
        bool sentAll = true; // The packet in hand has everything: nothing was said before it was written
        int sentSerial;      // Moves as what the packet in hand carries does
        bool readsStale = true;
        int enabledSeen = -1, hearingSeen = -1, viewsHearingSeen = -1, singletonsSeen = -1;
        bool everythingSeen;
        bool[] asked = Array.Empty<bool>(); // The types a script asked for, read from then on...
        int[] askedAt = Array.Empty<int>(); // ...the packet each was last written again for...
        readonly HashSet<string> askedNames = new HashSet<string>(); // ...and their names, which a new build's schema keeps
        int[] ownerOf = Array.Empty<int>(); // A type of local fields: its component's or singleton's; any other, itself
        // The schema's type of each generated component and singleton class, and where each is among those bound
        readonly Dictionary<Type, int> typeOfKind = new Dictionary<Type, int>();
        readonly Dictionary<Type, int> singletonOf = new Dictionary<Type, int>();
        int shownCount; // The entities of the packet in hand that Show went through
        // Which GameObject showed each of the last frame's entities, and a count that moves only as that changes: what
        // goes through a class's every instance asks it, and does so only in a frame where it moved (PurrIdentities)
        PurrEntity[] byRowWas = Array.Empty<PurrEntity>();
        int shownWas;
        int shownSerial;

        // Bytes of a packet kept from one frame for the next to be compared with (a section's, or the entities'): in
        // memory of its own, which grows to the largest it held and is freed as the game ends
        struct Kept
        {
            IntPtr bytes;
            long room, size;
            // The packet's stamp of them (PurrPacket.Stamp, EntitiesStamp), 0 for none: bytes with the stamp of the
            // ones kept are the same bytes, and aren't looked at
            uint stamp;

            // Whether `size` bytes at `now` are the bytes last kept, which they are from here on
            public bool Same(byte* now, long size)
            {
                if (Is(now, size)) return true;
                Keep(now, size);
                return false;
            }

            // Whether `size` bytes at `now` are the bytes kept, which stay as they are
            public bool Is(byte* now, long size)
            {
                if (now == null) size = 0;
                return bytes != IntPtr.Zero && size == this.size - 1
                    && (size == 0 || global::Unity.Collections.LowLevel.Unsafe.UnsafeUtility.MemCmp(now, (void*)bytes, size) == 0);
            }

            // ...and with the stamp the packet gives them, which is theirs from here on where they are
            public bool Is(byte* now, long size, uint stamp)
            {
                if (Stamped(stamp)) return true;
                if (!Is(now, size)) return false;
                this.stamp = stamp;
                return true;
            }

            // Whether what has `stamp` is what is kept, by its stamp alone
            public bool Stamped(uint stamp) => stamp != 0 && stamp == this.stamp && bytes != IntPtr.Zero;

            // What is kept was made what has `stamp` where it lies
            public void Stamp(uint stamp) => this.stamp = stamp;

            // Keeps `size` bytes at `now`, whatever was kept
            public void Keep(byte* now, long size, uint stamp = 0)
            {
                if (now == null) size = 0;
                if (room < size || bytes == IntPtr.Zero)
                {
                    var wanted = Math.Max(Math.Max(size, 64), room * 2);
                    bytes = bytes == IntPtr.Zero ? Marshal.AllocHGlobal((IntPtr)wanted) : Marshal.ReAllocHGlobal(bytes, (IntPtr)wanted);
                    room = wanted;
                }
                if (size > 0) Buffer.MemoryCopy(now, (void*)bytes, room, size);
                this.stamp = stamp;
                this.size = size + 1; // One more than it holds, so nothing kept yet is no bytes kept
            }

            // What is kept, and how many bytes of it (-1 with nothing kept yet)
            public byte* At => (byte*)bytes;
            public long Held => size - 1;

            public void Free()
            {
                if (bytes != IntPtr.Zero) Marshal.FreeHGlobal(bytes);
                bytes = IntPtr.Zero;
                room = size = 0;
                stamp = 0;
            }
        }

        // A frame whose entities are the last frame's, each with the UnityEngine.Source it had, finds no GameObject
        // again: each is shown by the one that showed it.
        // `settled`: the last Show went through a packet whole, and nothing since made what it found untrue (a shown
        // GameObject destroyed, another map, another schema).
        Kept entitiesKept, sourcesKept;
        bool settled;
        int entitiesMoved; // Moves in a frame whose entities aren't the last one's, or one of which got its GameObject

        // Only a Source can be waiting for a scene or prefab. A scene's own entity has no GameObject,
        // and a row without a Source is found from the rules' own rows when a rule can newly match it.
        readonly List<int> waitingSources = new List<int>();
        internal int WaitingSourceCount => waitingSources.Count;
        internal int UnshownDataRetries, LiveUnshownSkips, LiveRowVisits;
        internal int LiveHeldPasses; // How many times a component's rows went straight into the last frame's (the tests)
        internal int LiveStored;     // ...and how many components were written

        internal static bool IsSceneContainer(PurrUnityMap map, int asset, int node)
        {
            if (node != 0) return false;
            var a = map?.Of(asset);
            return a != null && a.scene && a.nodes != null && a.nodes.Length != 0 && a.nodes[0] == "";
        }

        void WaitForSource(int row)
        {
            if (SourceOf(row, out var asset, out var node) && !ShownByNone(map, asset, node))
                waitingSources.Add(row);
        }

        // SendReads and Show share the rule definitions. A change stays pending for each until it has
        // acted on it, even when the packet already carried the component or another read intervenes.
        struct ViewRuleState
        {
            public string match;
            public GameObject prefab;
            public bool alive;
            public int made;     // How many of the objects that show an entity it made
            public Kept rows;    // The entities that had its component as the rules were last looked at...
            public Kept rowsWas; // ...and before that, in a look that found others
        }

        ViewRuleState[] rules = Array.Empty<ViewRuleState>();
        bool rulesDirty;
        readonly List<int> ruleCandidates = new List<int>();

        void ClearRuleSnapshot()
        {
            for (var i = 0; i < rules.Length; i++) FreeRule(ref rules[i]);
            rules = Array.Empty<ViewRuleState>();
            rulesDirty = false;
        }

        static void FreeRule(ref ViewRuleState rule)
        {
            rule.rows.Free();
            rule.rowsWas.Free();
        }

        void CheckRules()
        {
            if (rules.Length != views.Count)
            {
                for (var i = views.Count; i < rules.Length; i++) FreeRule(ref rules[i]);
                Array.Resize(ref rules, views.Count);
                readsStale = rulesDirty = true;
            }
            for (var i = 0; i < rules.Length; i++)
            {
                var rule = views[i];
                var prefab = rule?.prefab;
                var alive = prefab != null;
                ref var seen = ref rules[i];
                if (ReferenceEquals(seen.match, rule?.match) && ReferenceEquals(seen.prefab, prefab) && seen.alive == alive) continue;
                seen.match = rule?.match;
                seen.prefab = prefab;
                seen.alive = alive;
                readsStale = rulesDirty = true;
            }
        }

        // An object a rule made shows its entity from here on, or no more (-1)
        void RuledBy(PurrEntity view, int rule)
        {
            if ((uint)view.Rule < (uint)rules.Length) rules[view.Rule].made--;
            view.Rule = rule;
            if ((uint)rule < (uint)rules.Length) rules[rule].made++;
        }

        // Every rule's rows are the frame's, which found each entity's object by the rules (ViewOf, Same)
        void KeepRules(bool read)
        {
            CheckRules();
            for (var i = 0; i < rules.Length; i++)
            {
                var type = read && !string.IsNullOrEmpty(rules[i].match) ? schema.TypeIndex(rules[i].match) : -1;
                uint* entities = null;
                var n = type < 0 ? 0 : packet.Rows((uint)type, out _, out entities, out _);
                rules[i].rows.Same((byte*)entities, (long)n * sizeof(uint));
            }
        }

        // The objects rule `i` made whose entities have its component no more: those of its rows the last time that
        // are none of the frame's `n` now, each where its entity is in a carried frame
        void Unmatched(int i, bool same, uint* now, int n, int count, bool carried)
        {
            ref var rule = ref rules[i];
            var kept = same ? rule.rows : rule.rowsWas;
            var had = (uint*)kept.At;
            var at = 0;
            for (long k = 0, m = kept.Held / sizeof(uint); k < m; k++)
            {
                var e = carried ? Now(had[k]) : (int)had[k];
                if ((uint)e >= (uint)count) continue; // Its entity went
                if (at >= n || now[at] != (uint)e) at = Lower(now, n, (uint)e); // (The next one, but where one came or went)
                if (at < n && now[at] == (uint)e) at++;
                else if (byRow[e] is { } view && view.Rule == i) ruleCandidates.Add(e);
            }
        }

        // What the rules say of the frame's entities where that can be other than it was: an entity nothing showed gets
        // the object of the first rule it matches, and one a rule's object shows gets another, or none, once that is
        // another rule's or no rule's. True where one did.
        // An unchanged set of entity indices can still name different entities where carried rows shifted.
        // Collect indices before ViewOf, which can ask for more types and replace the packet. Only a change
        // to a rule naming a prefab needs to search for it among the entities.
        bool RetryRules(int count, int shiftedFrom, bool carried)
        {
            CheckRules();
            var changed = rulesDirty;
            rulesDirty = false;
            var later = 0; // How many objects the rules after the one at hand made
            if (changed)
            {
                // Each object by the rule that made it, as the rules are now
                for (var i = 0; i < rules.Length; i++) rules[i].made = 0;
                RuledObjects(shown, count);
                RuledObjects(shownLocal, count);
            }
            else for (var i = 0; i < rules.Length; i++) later += rules[i].made;
            for (var i = 0; i < rules.Length; i++)
            {
                ref var rule = ref rules[i];
                later -= rule.made;
                if (!rule.alive || string.IsNullOrEmpty(rule.match)) continue;
                if (changed)
                {
                    var prefab = schema.PrefabIndex(rule.match);
                    if (prefab >= 0)
                    {
                        for (var e = 0; e < count; e++)
                            if (ReferenceEquals(byRow[e], null) && packet.Entity(e).prefab == (uint)prefab) ruleCandidates.Add(e);
                    }
                }
                var type = schema.TypeIndex(rule.match);
                if (type < 0) continue;
                var n = packet.Rows((uint)type, out _, out var entities, out _);
                var same = rule.rows.Is((byte*)entities, (long)n * sizeof(uint));
                if (!same)
                {
                    (rule.rows, rule.rowsWas) = (rule.rowsWas, rule.rows);
                    rule.rows.Keep((byte*)entities, (long)n * sizeof(uint));
                }
                if (rule.made > 0 && !changed && (!same || shiftedFrom < count)) Unmatched(i, same, entities, n, count, carried);
                var from = !same || changed ? 0 : shiftedFrom;
                if (from >= count) continue;
                for (var k = 0; k < n; k++)
                {
                    var e = entities[k];
                    if (e < (uint)from || e >= (uint)count) continue;
                    var view = byRow[e];
                    if (ReferenceEquals(view, null) || later > 0 && view.Rule > i) ruleCandidates.Add((int)e);
                }
            }

            // Keep packet order across multiple rules. RuleFor picks the first matching rule, as on a full frame.
            if (ruleCandidates.Count > 1) ruleCandidates.Sort();
            var found = false;
            for (var k = 0; k < ruleCandidates.Count; k++)
            {
                var row = ruleCandidates[k];
                if (k > 0 && row == ruleCandidates[k - 1]) continue;
                if (sourceType >= 0 && Row(sourceType, row) >= 0) continue;
                var view = byRow[row];
                if (ReferenceEquals(view, null)) UnshownDataRetries++;
                else
                {
                    if (StillRules(view, row)) continue;
                    (view.entity.local ? shownLocal : shown).Remove(view.entity.Key);
                    Release(view);
                    byRow[row] = null;
                    found = true;
                }
                if (ViewOf(row) != null) found = true;
            }
            ruleCandidates.Clear();
            return found;
        }

        // The rows of the objects a rule made, each to be asked of again
        void RuledObjects(Dictionary<PurrEntityId, PurrEntity> byId, int count)
        {
            foreach (var view in byId.Values)
            {
                if (ReferenceEquals(view, null) || view.Rule < 0) continue;
                view.Rule = int.MaxValue; // (Its number may be another rule's now: StillRules says which)
                if ((uint)view.Row < (uint)count && ReferenceEquals(byRow[view.Row], view)) ruleCandidates.Add(view.Row);
            }
        }

        // Whether the object a rule made is still the one its entity is shown by, by whichever rule
        bool StillRules(PurrEntity view, int row)
        {
            var rule = RuleFor(packet.Entity(row), row);
            if (rule < 0 || !ReferenceEquals(views[rule].prefab, view.MadeFrom)) return false;
            RuledBy(view, rule);
            return true;
        }

        // How many frames looked up every entity's GameObject, and how many went through them for what is on and off
        // (PurrRunner.Active.cs): what a test counts, as a frame at rest does neither
        internal int Finds, ActiveLooks;
        // ...and how many objects Unity was asked of or written to be placed (Place): none for one that stands
        internal int Placings;
        // The frame's Transforms as the last frame placed them (the packet's section of them: each row's entity, then
        // the values), which the next frame's are held against in the packet's own bytes; whether every shown object
        // is where that pass put it; and the rows placed every frame whatever their Transform says (PlaceAll)
        Kept placedKept;
        bool placedWhole, placingWhole;
        // ...how many rows that section had, how wide, and whether they were in the order of the packet's entities:
        // what a frame in which an entity came or went holds its rows against (PlaceCarried)
        int placedRows;
        uint placedStride;
        bool placedOrdered;
        readonly List<int> placedEachFrame = new List<int>();
        // The Transform's rows of the packet in hand, while a frame's objects are placed: its values and their size,
        // each entity's row among them (made when a row is first asked by its entity), and the entities' own rows
        byte* placeValues, placeEntities;
        uint placeStride;
        int[] placeTable;
        bool placeTabled;

        // A GameObject that showed an entity was destroyed by something else
        internal void ViewLost()
        {
            settled = false;
            PacketMoved?.Invoke(this);
        }

        void MovePacket()
        {
            packetSerial++;
            PurrPacketMoves.At++;
            PacketMoved?.Invoke(this);
        }

        // Whether the packet's `count` entities are the ones Show last went through, row for row, each with the
        // UnityEngine.Source it had; they are what the next frame's are compared with. `carry`: they are not, and the
        // ones Show last went through are kept beside them (entitiesWas, sourcesWas), for Carry to find the frame's
        // objects from.
        bool SameEntities(int count, out bool carry)
        {
            carry = false;
            byte* sources = null;
            long sourcesSize = 0;
            var n = 0;
            uint stride = 0;
            uint* rowEntities = null;
            uint sourcesStamp = 0;
            if (sourceType >= 0)
            {
                sourcesStamp = packet.Stamp((uint)sourceType);
                n = packet.Rows((uint)sourceType, out stride, out rowEntities, out var values);
                if (n > 0)
                {
                    sources = (byte*)rowEntities;
                    sourcesSize = values - sources + (long)n * stride;
                }
            }
            var size = (long)count * PurrPacket.EntityBytes;
            if (entitiesKept.Is(packet.Entities, size, packet.EntitiesStamp) && sourcesKept.Is(sources, sourcesSize, sourcesStamp)) return settled && count == shownCount;
            // Both are the frame's from here, whichever differed, and the last frame's are kept one frame more
            (entitiesKept, entitiesWas) = (entitiesWas, entitiesKept);
            (sourcesKept, sourcesWas) = (sourcesWas, sourcesKept);
            entitiesKept.Keep(packet.Entities, size, packet.EntitiesStamp);
            sourcesKept.Keep(sources, sourcesSize, sourcesStamp);
            sourceRowsWas = sourceRows;
            sourceStrideWas = sourceStride;
            sourcesOrderedWas = sourcesOrdered;
            sourceRows = n;
            sourceStride = stride;
            sourcesOrdered = Ordered(rowEntities, n);
            carry = settled && shownCount == shownWas && entitiesWas.Held == (long)shownCount * PurrPacket.EntityBytes;
            return false;
        }

        /// <summary>Which GameObject shows an entity of the project's prefabs and scenes.</summary>
        public PurrUnityMap map { get; private set; } = new PurrUnityMap();
        int sourceType = -1, sourceAsset = -1, sourceNode = -1; // UnityEngine.Source in the schema, and its fields' offsets
        readonly Dictionary<string, GameObject> prefabByGuid = new Dictionary<string, GameObject>();
        // The pool: GameObjects of entities that went, inactive under poolRoot, by the prefab they're of
        readonly Dictionary<GameObject, Stack<GameObject>> pooled = new Dictionary<GameObject, Stack<GameObject>>();
        Transform poolRoot;
        int makingRow = -1;

        // Play in the editor from a scene of Purr entities with no runner of its own (a level, opened alone): one is
        // made, which runs the match with the scenes open.
        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void ResetProjectKeyCache()
        {
            PurrProjectKey.ResetCache();
        }

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
        static void RunnerForOpenScenes()
        {
            if (!Application.isEditor || FindAnyObjectByType<PurrRunner>() != null) return;
            var entity = FindAnyObjectByType<PurrEntity>();
            if (entity != null) MakeFor(entity.gameObject.scene);
        }

        // The scene this runner was made for by itself, by its path ("" for one not saved yet), or null for a runner
        // somebody added: its Inspector says so, and offers to add one to that scene (Editor/PurrRunnerEditor.cs)
        internal string madeFor => made ? madeForPath : null;

        // Unity keeps private fields through a script reload, and a null string comes back as "": whether it was made
        // is a field of its own, or every runner in an open scene would be one after a reload
        bool made;
        string madeForPath;

        internal static void MakeFor(UnityEngine.SceneManagement.Scene scene)
        {
            var runner = new GameObject("Purr").AddComponent<PurrRunner>();
            runner.made = true;
            runner.madeForPath = scene.path ?? "";
        }

        // One made so has no start flags, so its match waits for the game to call Session. Somebody who forgot the runner
        // sees a scene where nothing moves: said once a Play, unless the game asked for a match by then
        static bool madeSaid;
        float madeWaits;

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void MadeStartOver() => madeSaid = false;

        void SayMade(float seconds)
        {
            if (madeSaid || !made || managed || dedicatedConnect) return;
            if (matchHad || state != PurrSessionState.Offline || statusNow.startHeld != 0 || statusNow.consensus != 0 || sessionAsked.Count > 0)
            {
                madeWaits = 0f;
                return;
            }
            madeWaits += Mathf.Min(seconds, 0.25f);
            if (madeWaits < 1f) return;
            madeSaid = true;
            var scene = madeForPath.Length > 0 ? System.IO.Path.GetFileNameWithoutExtension(madeForPath) : "This scene";
            Debug.LogWarning($"Purr: {scene} has no PurrRunner, so its match hasn't started. To start one when you press Play, add a runner with GameObject > PurrNet Cheetah > Runner. To start it from code, call Session.Start().", this);
        }

        // A project that starts in a scene with no simulated object (a menu) has no runner as Play starts: one is made
        // as the first scene with simulated objects is loaded, in the editor and in a player, whose next match starts
        // with that scene (OpeningScenes), or waits for a network that says when (PurrNet's NetworkManager). Simulates is the
        // C# side's: a scene has an object of a simulated class. LaterRunners is off for this repository's tests that
        // load a scene and make its runner themselves.
        internal static bool LaterRunners = true;
        internal static Func<UnityEngine.SceneManagement.Scene, bool> Simulates;
        // The C# side's too: the nearest object, a component's own or one above it, with a simulated class, or null.
        // What a network with objects of its own on the match's GameObjects asks (IPurrNetworkViews).
        internal static Func<Component, GameObject> SimulatedOver;
        static readonly List<GameObject> laterRoots = new List<GameObject>();

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
        static void RunnerForLaterScenes()
        {
            UnityEngine.SceneManagement.SceneManager.sceneLoaded -= LaterScene;
            UnityEngine.SceneManagement.SceneManager.sceneLoaded += LaterScene;
        }

        static void LaterScene(UnityEngine.SceneManagement.Scene scene, UnityEngine.SceneManagement.LoadSceneMode mode)
        {
            if (!Application.isPlaying || current != null || !LaterRunners) return;
            if (FindAnyObjectByType<PurrRunner>() != null) return;
            var simulated = Simulates != null && Simulates(scene);
            if (!simulated)
            {
                scene.GetRootGameObjects(laterRoots);
                foreach (var root in laterRoots) simulated |= root.GetComponentInChildren<PurrEntity>(true) != null;
                laterRoots.Clear();
            }
            if (simulated) MakeFor(scene);
        }

        void OnEnable()
        {
            if (disableAfterRead) { disableAfterRead = false; return; }
            if (current != null && current != this && current.GivesWay(this))
            {
                // The game is in no match, and came to a level that starts one by itself: with the level's own settings
                var last = current;
                foreach (var (scene, _) in last.scenesLeft) scenesLeftBefore.Add(scene);
                last.enabled = false;
                Destroy(last);
            }
            if (current != null && current != this)
            {
                // One at a time, as the game's state is the process's: a scene's own, for playing from it, gives way
                // when the running match loads that scene
                if (Application.isPlaying)
                {
                    current.SaysLevelsRunner(this);
                    Destroy(this);
                }
                else enabled = false;
                return;
            }
            current = this;
            PurrPacketMoves.At++;
            // The match decides which of the project's scenes are loaded: this goes on whichever it unloads
            if (Application.isPlaying && transform.parent == null) DontDestroyOnLoad(gameObject);
            // A network that says when the game starts (PurrNet's connection): nothing runs until it does, unless
            // connecting directly to a native dedicated server (`--connect` in Arguments or Session.Connect while waiting).
            if (networkNow is UnityEngine.Object gone && gone == null) networkNow = null; // One that was destroyed
            networkNow ??= FindOwnNetwork();
            managed |= networkNow is IPurrNetworkStart;
            dedicatedConnect = HasConnectArgument(arguments);
            dedicatedSeenActive = false;
            pendingConnect = null;
            if (dedicatedConnect)
            {
                // Dedicated server connections use Purr's own UDP/hosted transport, not PurrNet's NetworkManager.
                waitingNetwork = networkNow;
                networkNow = null;
            }
            waitingNow = Application.isPlaying && !dedicatedConnect && networkNow is IPurrNetworkStart when && when.Start == null;
            if (waitingNow && askedEarly.Count > 0)
            {
                var early = askedEarly[0];
                var why = $"{early.member} was called before the level loaded, and this level's match starts with its NetworkManager. Start the host or client on the NetworkManager instead.";
                Debug.LogError("Purr: " + why, this);
                askedEarly.Clear();
                early.done?.Invoke(false, PurrDisconnect.Failed, why, "");
            }
            if (!waitingNow) Begin();
        }

        // Whether this one, whose game is in no match with nothing asked for, gives way to a level's own that starts one
        bool GivesWay(PurrRunner level)
        {
            if (!Application.isPlaying || waitingNow || managed || dedicatedConnect || menuWaits) return false;
            if (level.StartWords() == null && !level.StartsServer) return false;
            if (embed == IntPtr.Zero) return true; // Its game didn't start
            if (sessionAsked.Count > 0 || awaited.Count > 0 || joinsServer) return false;
            PurrEmbedStatus now;
            library.Status(embed, &now);
            return (PurrSessionState)now.state == PurrSessionState.Offline && now.startHeld == 0 && now.consensus == 0;
        }

        internal bool managed; // A NetworkManager has said when its game starts, so its start flags don't, even once that's gone
        bool waitingNow; // For the network to say how the game starts
        bool dedicatedConnect; // Started directly via `--connect` or `Session.Connect` while waiting on IPurrNetworkStart
        bool dedicatedSeenActive; // Saw non-Offline state (or explicit Leave) during a dedicatedConnect match
        IPurrNetwork waitingNetwork; // Stashed IPurrNetwork (e.g. PurrManagerNetwork) restored when leaving dedicatedConnect
        string pendingConnect; // Formatted `--connect` argument queued when `Session.Connect` wakes a waiting runner

        /// <summary>
        /// The start flags of a runner added in the editor, a NetworkManager's own defaults: the editor hosts, clones
        /// and built players join, and a server build runs the match with no player of its own.
        /// </summary>
        public const PurrStartFlags DefaultServerFlags = PurrStartFlags.ServerBuild | PurrStartFlags.Editor;

        /// <summary>The start flags a new runner has for joining: the editor, its clones and built games.</summary>
        public const PurrStartFlags DefaultClientFlags = PurrStartFlags.ClientBuild | PurrStartFlags.Editor | PurrStartFlags.Clone;

        /// <summary>
        /// How the start flags start this game: "--start" to play alone, "--host 5000" to host, "--host 5000
        /// --no-player" to run the match without playing in it, "--connect 127.0.0.1:5000" to join. Null when no match
        /// starts until the game calls <c>Session</c>.
        /// </summary>
        public string StartWords()
        {
            var server = PurrStartContext.Has(startServerFlags);
            var client = PurrStartContext.Has(startClientFlags);
            var mode = hosting;
            if (mode == PurrHostingMode.SinglePlayer) return server || client ? "--start" : null;
            // A Consensus room has no host: whoever comes first makes it, and the others join it. (With a port, the game
            // would host on this machine and in no Consensus room)
            if (mode == PurrHostingMode.Consensus) return server || client ? "--host" : null;
            // The server is a program of its own, which the editor starts (StartsServer): the game only joins it
            if (server && mode != PurrHostingMode.DedicatedServer)
            {
                // (A transport has a port of its own, or none)
                return (networkNow != null ? "--host" : "--host " + port.ToString(System.Globalization.CultureInfo.InvariantCulture)) + (client ? "" : " --no-player");
            }
            if (!client) return null;
            if (networkNow != null)
            {
                var at = (networkNow as IPurrNetworkJoins)?.JoinsAt;
                return string.IsNullOrWhiteSpace(at) ? null : "--join " + at.Trim();
            }
            if (JoinsTestRoom) return "--join " + TestRoom;
            return "--connect " + FormatConnectArgument(ServerAddress, port);
        }

        internal string ServerAddress => string.IsNullOrWhiteSpace(address) ? "127.0.0.1" : address.Trim();

        // Whether the start flags have this editor run the project's dedicated server (PurrRunner.Server.cs)
        internal bool StartsServer => Application.isEditor && hosting == PurrHostingMode.DedicatedServer && PurrStartContext.Has(startServerFlags);

        // The code of the room the start flags' games meet in, with nothing to set or pass on: one a computer and a game,
        // so testing is one developer's own. A development build has the code of the computer that built it (PurrBuilt)
        // and finds its editor from anywhere; a release build has its own machine's, so a game released with its flags
        // on doesn't put its players in one room.
        internal static string TestRoom =>
#if PURR_DEVELOPMENT && !UNITY_EDITOR
            !string.IsNullOrEmpty(PurrBuilt.TestRoom) ? PurrBuilt.TestRoom :
#endif
            TestRoomOf(Device);

        static string TestRoomOf(string device)
        {
            // FNV-1a over the game and the device, mixed so that two a letter apart have codes nothing alike
            var hash = 14695981039346656037ul;
            foreach (var b in Encoding.UTF8.GetBytes(Application.productName + "\n" + device)) hash = (hash ^ b) * 1099511628211ul;
            hash = (hash ^ (hash >> 33)) * 0xff51afd7ed558ccdul;
            hash ^= hash >> 33;
            var code = new char[6];
            for (var i = 0; i < code.Length; i++, hash >>= 5) code[i] = RoomLetters[(int)(hash & 31)];
            return new string(code);
        }

        static string device;

        // This computer, the same for its editor, clones and built players. A phone and a web page make one up and keep
        // it: a shipped app that reads its device's own ID has to declare that to the stores
        static string Device
        {
            get
            {
                if (device != null) return device;
#if UNITY_EDITOR || UNITY_STANDALONE
                device = SystemInfo.deviceUniqueIdentifier;
                if (!string.IsNullOrEmpty(device) && device != SystemInfo.unsupportedIdentifier) return device;
#endif
                const string key = "PurrNet.Cheetah.Device";
                device = PlayerPrefs.GetString(key, "");
                if (device.Length > 0) return device;
                device = Guid.NewGuid().ToString("N");
                PlayerPrefs.SetString(key, device);
                PlayerPrefs.Save();
                return device;
            }
        }

        const string RoomLetters = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ"; // PURR_ROOM_CODE_LETTERS

        static bool HasSessionArgument(List<string> words) =>
            words.Contains("--start") || words.Contains("--host") || words.Contains("--join") || words.Contains("--connect");

        internal static bool HasConnectArgument(string text)
        {
            if (string.IsNullOrWhiteSpace(text)) return false;
            var parts = text.Split((char[])null, StringSplitOptions.RemoveEmptyEntries);
            for (var i = 0; i + 1 < parts.Length; i++)
            {
                if (parts[i] == "--connect" && !string.IsNullOrWhiteSpace(parts[i + 1])) return true;
            }
            return false;
        }

        internal static string FormatConnectArgument(string address, uint port)
        {
            var trimmed = (address ?? "").Trim();
            if (trimmed.Length == 0 || port == 0 || port > 65535u) return trimmed;
            var slash = trimmed.LastIndexOf('/');
            var host = slash >= 0 ? trimmed.Substring(0, slash) : trimmed;
            if (host.Length == 0 || host.IndexOf(':') >= 0) return trimmed;
            var portText = port.ToString(System.Globalization.CultureInfo.InvariantCulture);
            return slash >= 0 ? $"{host}:{portText}{trimmed.Substring(slash)}" : $"{host}:{portText}";
        }

        static void StripSessionArguments(List<string> words)
        {
            foreach (var word in new[] { "--start", "--no-player", "--host", "--join", "--connect" })
            {
                for (var i = words.IndexOf(word); i >= 0; i = words.IndexOf(word))
                {
                    var takes = word == "--join" || word == "--connect"
                        || (word == "--host" && i + 1 < words.Count && words[i + 1].Length > 0 && char.IsDigit(words[i + 1][0]));
                    words.RemoveRange(i, Math.Min(takes ? 2 : 1, words.Count - i));
                }
            }
        }

        /// <summary>Whether the runner is waiting for its network before it starts the game.</summary>
        public bool waiting => waitingNow;

        void Begin()
        {
            restoringCheckpoint = false;
            PhysicsStart(); // What the mirror keeps of a game, begun again (PurrRunner.Physics.cs)
            Physics2DStart(); // ...and of its 2D (PurrRunner.Physics2D.cs)
            PurrComponent.StartOver(); // What's read is this runner's to find out
            PurrSingletonComponent.StartOver(); // Local singletons' components a scene has are written into this game
            refused.Clear(); // A game started again says its refused writes again
            scenesOpen.Clear();
            scenesStarted.Clear();
            scenesKept.Clear();
            for (var i = 0; i < UnityEngine.SceneManagement.SceneManager.sceneCount; i++)
            {
                var scene = UnityEngine.SceneManagement.SceneManager.GetSceneAt(i);
                if (scenesLeftBefore.Contains(scene)) // Of the last match, whose runner gave way: they go now
                {
                    scenesKept.Add(scene);
                    continue;
                }
                scenesOpen.Add(scene.path);
                scenesStarted.Add(scene);
            }
            scenesLeftBefore.Clear();
            scenesMissing.Clear();
            carriedSaid.Clear();
            sceneOf.Clear();
            sceneLoads.Clear();
            placeTaken = 0;
            firstHeld = keptForFirst = false;
#if UNITY_EDITOR
            firstLet = null;
#endif
            scenesCleared.Clear();
            toUnload.Clear();
            scenesLeft.Clear();
            scenesHeld.Clear();
            scenesGoing.Clear();
            scenesToSettle.Clear();
            handLoadsSaid.Clear();
            scenesMatch = -1;
            scenesTold.Clear();
            scenesClosing.Clear();
            scenesOut.Clear();
            handLoaded.Clear();
            UnityEngine.SceneManagement.SceneManager.sceneLoaded += SceneLoaded;
            UnityEngine.SceneManagement.SceneManager.sceneUnloaded += SceneUnloaded;
            library = PurrLibrary.Open(PurrLibrary.PlayFolder);
            if (library == null)
            {
                enabled = false;
                return;
            }
            holdsStarts = ReadStartScenes(); // The scenes open, which its matches start with
            embed = Create();
            gameMade = ++gamesMade;
            profilingApplied = false; // A new embed measures nothing until it's told
            takesCodesSaid = null;    // ...and knows nothing of the network's codes
            smoothingApplied = 1f;
            if (embed != IntPtr.Zero && FindDesyncCheck != null && FindDesyncCheck()) library.DesyncCheck(embed, 1);
            if (embed != IntPtr.Zero && networkSelf != 0) library.NetworkSelf(embed, networkSelf);
            if (embed != IntPtr.Zero) AuthenticationStart(); // Before its first frame: the match it starts with asks too
            ConsensusStart();
            quitHeard = false;
            objects.Clear(); // Another game: its fields hold none of the last one's
            objectIds.Clear();
            assetsRun++;
            inputWaits = inputsGiven.Count > 0;
            assets ??= new PurrAssets(this);
            Said(); // Why it didn't start, or what its start said
            if (embed == IntPtr.Zero)
            {
                Debug.LogError("Purr: the game didn't start. See the errors above in the Console.", this);
                enabled = false;
                return;
            }
            LoadSchema();
#if PURR_HAS_CONSOLE_PANEL
            LoadShortcuts();
#endif
            OpenWithStartScenes();
            KeepTicks();
            sessionAsked.AddRange(askedEarly); // Asked in a menu, before this level: with its match
            askedEarly.Clear();
            ServerBegin();
            if (Application.isPlaying && startsItself) Started?.Invoke(this);
            if (runInBackground && Application.isPlaying) Application.runInBackground = true;
        }

        // What the embedded game takes (purr/embed.h), each with the values it's followed by: the first word it
        // doesn't take, or null. purr run's others (--players, --capture, --size...) are for its own window.
        public static string UnknownArguments(List<string> words)
        {
            for (var i = 1; i < words.Count; i++)
            {
                switch (words[i])
                {
                case "--stats":
                case "--start":
                case "--no-player":
                    break;
                case "--host":
                    if (i + 1 < words.Count && words[i + 1].Length > 0 && char.IsDigit(words[i + 1][0])) i++;
                    break;
                case "--join":
                case "--connect":
                case "--seed":
                case "--room":
                case "--data-dir":
                    if (i + 1 >= words.Count) return words[i] + " without a value";
                    i++;
                    break;
                default:
                    return words[i];
                }
            }
            return null;
        }

        IntPtr Create()
        {
            matchHad = false;
            var words = new List<string> { "unity" };
            words.AddRange(arguments.Split((char[])null, StringSplitOptions.RemoveEmptyEntries));
            var unknown = UnknownArguments(words);
            if (unknown != null)
            {
                Debug.LogWarning($"Purr: the runner's Arguments have {unknown}, which isn't supported in Unity. Use " +
                                 "--start, --host [port], --no-player, --join <code>, --connect <address>, --seed <n>, --data-dir <folder> or --stats.", this);
            }
            if (!string.IsNullOrEmpty(pendingConnect))
            {
                StripSessionArguments(words);
                words.Add("--connect");
                words.Add(pendingConnect);
                pendingConnect = null;
            }
            // What carries the game's matches is the runner's to say, from the start: the match --host and --join ask
            // for is on it
            for (var i = words.IndexOf("--network"); i >= 0; i = words.IndexOf("--network")) words.RemoveRange(i, Math.Min(2, words.Count - i));
            if (networkNow is UnityEngine.Object gone && gone == null) networkNow = null; // One that was destroyed
            if (!dedicatedConnect) networkNow ??= FindOwnNetwork();
            if (networkNow != null)
            {
                words.Add("--network");
                words.Add(Carries(networkNow).ToString(System.Globalization.CultureInfo.InvariantCulture));
                if (networkNow is IPurrNetworkSaysLost) words.Add("--says-lost");
                if (networkNow is IConsensusNetwork relay)
                {
                    words.Add("--consensus");
                    if (relay.Opens) words.Add("--opens");
                }
            }
            // ...and what carries them where no network does, or once it's taken away
            HostingWords(words);
            if (networkNow == null && OpensTestRoom && !words.Contains("--room"))
            {
                words.Add("--room");
                words.Add(TestRoom);
            }
            // ...and the match it starts, hosts or joins by itself, by its start flags: where no NetworkManager carries its
            // matches (it has flags of its own), and neither its Arguments nor the menu before asked for one
            startsServer = false;
            if (Application.isPlaying && FlagsApply && !HasSessionArgument(words))
            {
                var start = StartWords();
                startsServer = StartsServer;
                joinsServer = startsServer && start != null; // Once it runs, instead of now
                if (start != null && !startsServer)
                {
                    var joins = start.IndexOf(' '); // (A room's name may have spaces)
                    if (start.StartsWith("--join ", StringComparison.Ordinal)) words.AddRange(new[] { "--join", start.Substring(joins + 1) });
                    else words.AddRange(start.Split(' '));
                }
                else if (start == null && networkNow != null && PurrStartContext.Has(startClientFlags))
                    Debug.LogWarning("Purr: the PurrRunner's Start Client Flags have this game join a match as it starts, but its transport doesn't say where. Set the transport's address or room name, or call Session.Join(address) from your game.", this);
            }
            startsItself = HasSessionArgument(words);
            // ...and how the game starts, where the network says: hosting its match, or in another machine's
            if (Application.isPlaying && networkNow is IPurrNetworkStart how)
            {
                var start = how.Start;
                if (!string.IsNullOrEmpty(start))
                {
                    StripSessionArguments(words);
                    words.AddRange(start.Split((char[])null, StringSplitOptions.RemoveEmptyEntries));
                }
            }
            // A phone's app's own files are where Unity says: the game's saves go beside Unity's
            if ((Application.platform == RuntimePlatform.Android || Application.platform == RuntimePlatform.IPhonePlayer)
                && !words.Contains("--data-dir"))
            {
                words.Add("--data-dir");
                words.Add(Application.persistentDataPath);
            }
            TickRateWords(words);
            TimeoutWords(words);
            LateJoinWords(words);
            // The embed keeps what it's given (its arguments, its save folder's path): they last as long as it does
            FreeCreated();
            var strings = created;
            IntPtr Str(string s)
            {
                var bytes = Encoding.UTF8.GetBytes(s + "\0");
                var p = Marshal.AllocHGlobal(bytes.Length);
                Marshal.Copy(bytes, 0, p, bytes.Length);
                strings.Add(p);
                return p;
            }
            var key = networkNow == null ? PurrProjectKey.Resolve(projectKey) : PurrProjectKey.Clean(projectKey);
            effectiveProjectKey = key ?? "";
            var argv = Marshal.AllocHGlobal(IntPtr.Size * words.Count);
            strings.Add(argv);
            {
                for (var i = 0; i < words.Count; i++) Marshal.WriteIntPtr(argv, i * IntPtr.Size, Str(words[i]));
                var desc = new PurrEmbedDesc
                {
                    argc = words.Count,
                    argv = argv,
                    gameName = Str(Application.productName),
                    relay = string.IsNullOrEmpty(relay) ? IntPtr.Zero : Str(relay),
                    // A player's game is linked in by hand; the editor's embed loads each build purr makes
                    game = library.Game,
                    pack = library.Pack,
                    packSize = (UIntPtr)library.PackSize,
#if UNITY_EDITOR
                    libraryDir = Str(PurrLibrary.PlayFolder),
#else
                    libraryDir = library.Game != IntPtr.Zero ? IntPtr.Zero : Str(PurrLibrary.PlayFolder),
#endif
                    projectKey = string.IsNullOrEmpty(key) ? IntPtr.Zero : Str(key),
                    startHeld = (byte)(holdsStarts ? 1 : 0), // For the scenes open (OpenWithStartScenes)
                    buildHint = Str(PurrLibrary.BuildHint),
#if UNITY_EDITOR
                    editor = 1,
#endif
                };
                return library.Create(&desc);
            }
        }

        readonly List<IntPtr> created = new List<IntPtr>(); // What the last Create gave the embed, freed once it's gone

        void FreeCreated()
        {
            foreach (var p in created) Marshal.FreeHGlobal(p);
            created.Clear();
        }

        // Whether the start flags are this game's to start by. Not where something said how already
        bool FlagsApply => !managed && !dedicatedConnect && askedEarly.Count == 0;

        void LoadSchema()
        {
            settled = false; // Another build's types: each entity's GameObject is found again
            ClearRuleSnapshot();
            uint size = 0;
            var bytes = library.Schema(embed, &size);
            schema = bytes == null || size == 0 ? null : PurrSchema.Parse(Encoding.UTF8.GetString(bytes, (int)size));
            bound = null;
            rows = Array.Empty<int[]>(); // By the schema's types
            rowsAt = Array.Empty<int>();
            rowsStamp = Array.Empty<uint>();
            rowsCount = Array.Empty<int>();
            rowsLocal = Array.Empty<bool>();
            // Its types are numbered anew: nothing's said of it yet, so its packets carry everything until it is
            var types = schema?.types.Length ?? 0;
            readsSaid = false;
            readsStale = true;
            sentAll = true;
            sentSerial++;
            asked = new bool[types];
            askedAt = new int[types];
            ownerOf = new int[types];
            for (var i = 0; i < types; i++)
            {
                ownerOf[i] = i;
                askedAt[i] = -1;
            }
            for (var i = 0; i < types; i++)
            {
                var local = schema.types[i].local;
                if ((uint)local < (uint)types) ownerOf[local] = i;
            }
            foreach (var name in askedNames)
            {
                var type = schema?.TypeIndex(name) ?? -1;
                if (type >= 0) asked[ownerOf[type]] = true;
            }
            ActiveBound(); // Whether its objects can be off (PurrRunner.Active.cs)
            LayerBound(); // Whether its entities have layers (PurrRunner.Layers.cs)
            ObstacleBound(); // ...obstacles (PurrRunner.Obstacles.cs)
            LinkBound(); // ...links (PurrRunner.Links.cs)
            TilesBound(); // ...and tilemaps (PurrRunner.Tiles.cs)
            LoadMap();
            // A page's program is still loading as its runner starts (the web): it has no schema until its first
            // packet, which comes here again. Nothing is found in a game that isn't there yet, and nothing said of
            // it; and what the runner asked of it as it started is asked once it is there.
            if (schema == null) return;
#if UNITY_WEBGL && !UNITY_EDITOR
            KeepTicks();
#endif
            SchemaBound?.Invoke(this);
        }

        // What each frame reads of the schema, found once for it rather than by name each frame: which of its
        // components, singletons and events the game's C# has classes of (PurrTypes), and where Purr's Transform is.
        struct LiveComponent
        {
            public int type, local; // The schema's type, and its local fields' (-1 for none)
            public uint size;
            public Type kind;
            public bool assets; // Its class hands Purr assets of Unity's (WriteAssets)
            // The object's component each of its rows was last written to, which the row's entity most often still has:
            // it is its view's while its Beside is that view (LiveOf). `rows` of them, the rest null.
            public PurrComponent[] byRow;
            public int rows;
            // Fast path when every row of this component had no shown GameObject on the last scan: skip revisiting the
            // section while byRow (shownSerial, count) and the component's entity-index array stay identical.
            public int unshownSerial;
            public int unshownCount;
            public Kept unshownEntities;
            // Fast path where each row with a GameObject had its component on the last scan, one that says when it is
            // destroyed: while the rows are of the same entities (heldEntities), each shown by the same object, and
            // none was destroyed, each row's values go straight into its component in byRow.
            public bool held;
            public int heldSerial, heldCount, heldDestroyed, heldBound;
            public Kept heldEntities;
            // The rows its components were last written from, and their local fields' rows: a component is written where
            // its own row is other bytes, so a field a script wrote stands until the match changes that entity's
            // component. `run`: the pass that kept them (PurrComponent.LiveRun), 0 for none.
            public Kept was, wasLocal;
            public int run;
            // What a component's fields are answered from beside its row: the packet's texts and lists, and which
            // GameObject shows an entity. Every row is written in a frame in which those are others.
            public bool texts, refers;
            public int wasTexts, wasEntities;
        }

        void FreeLiveComponents()
        {
            for (var b = 0; b < liveComponents.Length; b++)
            {
                liveComponents[b].unshownEntities.Free();
                liveComponents[b].heldEntities.Free();
                liveComponents[b].was.Free();
                liveComponents[b].wasLocal.Free();
                liveComponents[b].run = 0;
                liveComponents[b].held = false;
                liveComponents[b].rows = 0;
                liveComponents[b].byRow = null;
            }
        }

        struct LiveSingleton
        {
            public int type, local;
            public uint size;
            public Type kind;
            public Func<object> make;
            public bool assets;
        }

        PurrAssets assets;
        int assetsRun; // Goes up with each game started and each schema bound: what was handed before is handed again

        // Unity's own objects that the game's local fields hold (a UnityEngine.Material field, say): each has a
        // number, from 1, which is all Purr keeps of it (purr_embed_local_object) and what a field reads back as.
        // Kept while the game runs, as a field keeps its number through hot reloads.
        readonly List<UnityEngine.Object> objects = new List<UnityEngine.Object>();
        readonly Dictionary<UnityEngine.Object, uint> objectIds = new Dictionary<UnityEngine.Object, uint>();

        UnityEngine.Object ObjectOf(uint id) => id >= 1 && id <= (uint)objects.Count ? objects[(int)id - 1] : null;

        // One of Unity's objects a local field of the match's holds (its number, as the field has it), for a data struct
        // of dev.purrnet.cheetah.generated's: null for none, another kind, or one Unity destroyed
        public static T UnityObject<T>(PurrRunner runner, ulong id) where T : UnityEngine.Object
        {
            return runner != null && id <= uint.MaxValue ? runner.ObjectOf((uint)id) as T : null;
        }

        internal bool GiveObject(int type, uint offset, PurrEntityId entity, UnityEngine.Object item)
        {
            if (embed == IntPtr.Zero || type < 0) return false;
            return library.LocalObject(embed, (uint)type, offset, entity.birth, entity.lineage, ObjectNumber(item)) != 0;
        }

        // The number Purr knows one of Unity's objects by (0 for none), given one the first time
        internal uint ObjectNumber(UnityEngine.Object item)
        {
            uint id = 0;
            if (item != null && !objectIds.TryGetValue(item, out id))
            {
                objects.Add(item);
                id = (uint)objects.Count;
                objectIds[item] = id;
            }
            return id;
        }

        static bool HandsAssets(Type kind)
        {
            var method = kind.GetMethod("WriteAssets", System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic
                                                       | System.Reflection.BindingFlags.Public);
            return method != null && method.DeclaringType != typeof(PurrComponent) && method.DeclaringType != typeof(PurrSingleton);
        }

        struct LiveEvent
        {
            public Type kind; // null for a type that's no event of the C#'s
            public uint size;
            public Func<object> make;
            // ...and a struct the event is heard as too (a data struct of dev.purrnet.cheetah.generated's, or one the game's C# declares),
            // read from the bytes: null for none
            public Type valueKind;
            public PurrTypes.ValueReader read;
        }

        PurrSchema bound;   // The schema these are of...
        int boundTypes = -1; // ...and PurrTypes.Version
        bool live;           // The C# is this build's: its classes lay out what the packet has
        LiveComponent[] liveComponents = Array.Empty<LiveComponent>();
        LiveSingleton[] liveSingletons = Array.Empty<LiveSingleton>();
        LiveEvent[] liveEvents = Array.Empty<LiveEvent>();
        int transformType = -1, transformPosition, transformRotation, transformScale;

        void Bind()
        {
            if (bound == schema && boundTypes == PurrTypes.Version) return;
            bound = schema;
            boundTypes = PurrTypes.Version;
            live = schema != null && PurrTypes.Hash == schema.TypesHash;
            assetsRun++; // Another layout's fields are elsewhere: what Unity holds for them is handed again
            singletons.Clear();
            typeOfKind.Clear();
            singletonOf.Clear();
            readsStale = true;
            transformType = -1;
            FreeLiveComponents();
            liveComponents = Array.Empty<LiveComponent>();
            liveSingletons = Array.Empty<LiveSingleton>();
            liveEvents = Array.Empty<LiveEvent>();
            if (schema == null) return;
            var placed = schema.TypeIndex("Transform");
            var t = schema.Type(placed);
            var position = t?.Field("localPosition");
            var rotation = t?.Field("localRotation");
            var scale = t?.Field("localScale");
            if (position != null && rotation != null && scale != null && position.offset + 12 <= t.size && rotation.offset + 16 <= t.size
                && scale.offset + 12 <= t.size)
            {
                transformType = placed;
                transformPosition = (int)position.offset;
                transformRotation = (int)rotation.offset;
                transformScale = (int)scale.offset;
            }
            // Events the game's C# declares, which scripts hear as their structs: of any build, as no C# of purr's is
            // in between
            liveEvents = new LiveEvent[schema.types.Length];
            for (var i = 0; i < schema.types.Length; i++)
            {
                var type = schema.types[i];
                if (type.kind == "event" && PurrTypes.ValueEventOf(type.name, out var kind, out var read))
                    liveEvents[i] = new LiveEvent { valueKind = kind, size = type.size, read = read };
            }
            if (!live) return;
            var components = new List<LiveComponent>();
            foreach (var index in schema.components)
            {
                var type = schema.Type(index);
                var kind = PurrTypes.Of(type?.name);
                if (kind == null || !typeof(PurrComponent).IsAssignableFrom(kind)) continue;
                // Unity's own handed to Purr: a local part's, or a component of local entities' own (one with a placement)
                var binding = new LiveComponent { type = index, local = type.local, size = type.size, kind = kind,
                                                  assets = (type.local >= 0 || schema.Placed(index)) && HandsAssets(kind) };
                AnsweredFrom(type, ref binding.texts, ref binding.refers, 0);
                AnsweredFrom(schema.Type(type.local), ref binding.texts, ref binding.refers, 0);
                components.Add(binding);
                typeOfKind[kind] = index;
            }
            liveComponents = components.ToArray();
            var values = new List<LiveSingleton>();
            foreach (var index in schema.singletons)
            {
                var type = schema.Type(index);
                var kind = PurrTypes.Of(type?.name);
                if (kind == null || !typeof(PurrSingleton).IsAssignableFrom(kind)) continue;
                singletonOf[kind] = values.Count;
                typeOfKind[kind] = index;
                values.Add(new LiveSingleton { type = index, local = type.local, size = type.size, kind = kind, make = PurrTypes.Maker(type.name),
                                               assets = type.local >= 0 && HandsAssets(kind) });
            }
            liveSingletons = values.ToArray();
            for (var i = 0; i < schema.types.Length; i++)
            {
                var type = schema.types[i];
                var kind = PurrTypes.Of(type.name);
                if (kind == null || !typeof(PurrEvent).IsAssignableFrom(kind)) continue;
                liveEvents[i].kind = kind;
                liveEvents[i].size = type.size;
                liveEvents[i].make = PurrTypes.Maker(type.name);
            }
        }

        // What the fields of a value of `type` are answered from beside its own bytes (LiveComponent.texts, refers)
        void AnsweredFrom(PurrSchemaType type, ref bool texts, ref bool refers, int depth)
        {
            if (type == null) return;
            foreach (var f in type.fields)
            {
                switch (f.kind)
                {
                    case "int": case "float": case "bool": case "enum": break;
                    case "entity": refers = true; break;
                    case "text": texts = true; break;
                    case "struct" when depth < 32: AnsweredFrom(schema.Type(f.@ref), ref texts, ref refers, depth + 1); break;
                    default: texts = refers = true; break; // A container, of anything
                }
            }
        }

        // Counted up where the build's unity.json may be another: by the editor's half, which looks at the file between
        // frames (PurrBuild), so a frame of the runner's only compares two numbers and no file is asked about from it.
        // A player's map is its build's, which no build writes again.
        internal static int MapSerial;
        int mapSeen;
        // A map that could not be read (MapUnread): how many reads in a row have failed, when the next is due and
        // when the first failed, by the machine's clock, and whether the developer was told
        int mapTries;
        double mapAgain, mapFailed;
        bool mapWarned;
        // The match runs a build whose map isn't there yet: it takes a build's library the moment that is written, and purr
        // writes the map right after. An asset more or less in the project gives the others other numbers, so by the last
        // build's map each entity would be another prefab's. Until this build's is read (`mapAside`: what was read instead),
        // what shows an entity goes on showing it, a new one waits for its GameObject (SourceOf), and the scenes stay as
        // they are (FollowScenes). One that isn't there in five seconds won't come, and what is there is used.
        PurrUnityMap mapAside;
        double mapWaits;
        const double MapWaitsAtMost = 5.0;

        void LoadMap()
        {
            settled = false; // Another map of the prefabs and scenes: each entity's GameObject is found again
            mapSeen = MapSerial;
            ForgetCarried();
            // A player's is its build's: this runner's own where a scene was given one, else what the build put in the
            // player's first scene (PurrBuilt), and a file beside the game only where the build left neither
            var built = Application.isEditor ? null : PurrBuilt.Map;
            if (!string.IsNullOrEmpty(built)) map = PurrUnityMap.Parse(built);
            else if (PurrUnityMap.Read(PurrLibrary.PlayFolder, out var why) is PurrUnityMap read)
            {
                mapTries = 0;
                mapWarned = false;
                if (read.Fits(schema)) TakeMap(read);
                else if (map.assets.Length == 0 || !map.Fits(schema))
                {
                    if (mapAside == null) mapWaits = Time.realtimeSinceStartupAsDouble;
                    mapAside = read;
                }
                else mapAside = null; // Of a build the match takes later: it is read again then (LoadSchema)
            }
            else MapUnread(why);
            sourceType = schema?.TypeIndex("UnityEngine.Source") ?? -1;
            var t = sourceType >= 0 ? schema.Type(sourceType) : null;
            sourceAsset = (int?)t?.Field("asset")?.offset ?? -1;
            sourceNode = (int?)t?.Field("node")?.offset ?? -1;
            if (sourceAsset < 0 || sourceNode < 0) sourceType = -1;
            movesScenes = schema != null && schema.TypeIndex("UnityEngine.SceneContainer") >= 0;
        }

        void TakeMap(PurrUnityMap read)
        {
            for (var i = scenesTold.Count - 1; i >= 0; i--)
            {
                var told = scenesTold[i];
                var node = 0;
                read.Renumber(map, ref told.asset, ref node);
                if (told.asset == PurrUnityMap.Gone) scenesTold.RemoveAt(i);
                else scenesTold[i] = told;
            }
            for (var i = scenesOut.Count - 1; i >= 0; i--)
            {
                var (asset, until) = scenesOut[i];
                var node = 0;
                read.Renumber(map, ref asset, ref node);
                if (asset == PurrUnityMap.Gone) scenesOut.RemoveAt(i);
                else scenesOut[i] = (asset, until);
            }
            map = read;
            mapAside = null;
        }

        // The prefab or scene `view` was made of, as the map has it now, and its numbers there (PurrUnityMap.Renumber):
        // null for none, and for one that's gone
        PurrUnityMap.Asset SourceIn(PurrEntity view)
        {
            if (!ReferenceEquals(view.SourceMap, map))
            {
                map?.Renumber(view.SourceMap, ref view.SourceAsset, ref view.SourceNode);
                view.SourceMap = map;
            }
            return map?.Of(view.SourceAsset);
        }

        // The build's map is there and could not be read whole: another program holds its file, as the one that
        // writes it does for an instant, or it is being written in place (PurrUnityMap.Read). That is not a build
        // with no prefab and no scene. The match goes on with the map it had, which is no map of the file as it is
        // now and so stale still, and a frame asks again: 10 ms later, then 20, 40 and so on to a second apart, for
        // as long as it takes, with no build to say so. Nothing is said of one read within a second, which a
        // rename's instant is; of one that lasts, once.
        void MapUnread(string why)
        {
            var now = Time.realtimeSinceStartupAsDouble;
            if (mapTries == 0) mapFailed = now;
            mapAgain = now + Math.Min(0.01 * (1 << Math.Min(mapTries, 7)), 1.0);
            mapTries++;
            mapSeen = MapSerial - 1; // Not seen yet: the frames come to FollowMap until it is
            if (mapWarned || now - mapFailed < 1.0) return;
            mapWarned = true;
            Debug.LogWarning($"Purr: can't read {System.IO.Path.Combine(PurrLibrary.PlayFolder, "unity.json")}: {why}. The match keeps the last build's prefabs and scenes and tries again. If this stays, close programs using the file, or build the game again.", this);
        }

        // The build's map may be another than the one in hand (the editor's half counted MapSerial up), or the last
        // read of it failed and is due again: the only frames that ask about a file
        void FollowMap()
        {
            if (mapTries > 0 && Time.realtimeSinceStartupAsDouble < mapAgain) return;
            mapSeen = MapSerial;
            if ((mapAside ?? map).Stale(PurrLibrary.PlayFolder)) LoadMap(); // The prefabs and scenes were built again
            else mapTries = 0;
            if (mapAside == null) return;
            mapSeen = MapSerial - 1; // The match waits for it: looked at each frame
            if (Time.realtimeSinceStartupAsDouble - mapWaits < MapWaitsAtMost) return;
            Debug.LogWarning($"Purr: the match runs another build than {System.IO.Path.Combine(PurrLibrary.PlayFolder, "unity.json")} is of, so its entities can show as other prefabs. Stop Play and build the game again.", this);
            settled = false;
            TakeMap(mapAside);
        }

        // The Unity prefab of `guid`: this runner's own link to it, the player's build's (PurrBuilt), or in the editor,
        // the asset itself.
        GameObject PrefabOf(string guid)
        {
            if (prefabByGuid.TryGetValue(guid, out var found) && found != null) return found;
            found = null;
            foreach (var link in prefabs)
            {
                if (link != null && link.guid == guid) found = link.prefab;
            }
            if (found == null) found = PurrBuilt.PrefabOf(guid);
#if UNITY_EDITOR
            if (found == null)
            {
                var path = UnityEditor.AssetDatabase.GUIDToAssetPath(guid);
                if (!string.IsNullOrEmpty(path)) found = UnityEditor.AssetDatabase.LoadAssetAtPath<GameObject>(path);
            }
#endif
            prefabByGuid[guid] = found;
            return found;
        }

        // The packet entity's UnityEngine.Source, if it has one: a match entity's, or a local entity's of a Unity prefab
        // or scene local code spawned or loaded (local Scene.Load), which shows through its GameObject as a match one does
        bool SourceOf(int row, out int asset, out int node)
        {
            asset = node = -1;
            if (sourceType < 0) return false;
            var r = Row(sourceType, row);
            if (r < 0) return false;
            var value = packet.Row((uint)sourceType, r, out _);
            if (value == null) return false;
            if (mapAside != null) return SourceUntilMapped(row, out asset, out node);
            asset = *(int*)(value + sourceAsset);
            node = *(int*)(value + sourceNode);
            return true;
        }

        // ...while its numbers are of a map that isn't there yet (mapAside): by the last map, what its GameObject was made
        // of, or the scene it is the root of. None for an entity that has neither yet
        bool SourceUntilMapped(int row, out int asset, out int node)
        {
            asset = node = -1;
            var entity = packet.Entity(row);
            if ((entity.local ? shownLocal : shown).TryGetValue(entity.Key, out var view) && !ReferenceEquals(view, null) && view.SourceAsset >= 0)
            {
                asset = view.SourceAsset;
                node = view.SourceNode;
            }
            else if (sceneRoots.TryGetValue(new SceneRoot(entity), out var scene))
            {
                asset = scene;
                node = 0;
            }
            return true;
        }

        // A step of the end that runs others' code: a spawner's, a network's, whoever awaits the session. One that throws
        // is in the Console, and the end goes on. The embed has to end above all: its library runs one game at a time and
        // stays loaded, so one left running had every later Play refused until the editor was restarted.
        void Ends(Action step)
        {
            try
            {
                step();
            }
            catch (Exception e)
            {
                Debug.LogException(e, this);
            }
        }

        // The runner ends, and `view` shows nothing: one that stays (a scene's, a spawner's) shows none from here, one
        // destroyed knows its entity to its end, as Release has them
        void EndView(PurrEntity view, bool ofMatch)
        {
            if (ofMatch && networkNow is IPurrNetworkViews shows) shows.Unbound(this, view);
            view.Waking = false;
            view.Row = -1;
            view.Placed = false;
            view.PlacedUnder = null;
            view.Posed = false;
            view.Rule = -1;
            if (spawner != null && view.MadeFrom != null)
            {
                Home(view);
                spawner.Release(view.MadeFrom, view.gameObject);
            }
            else if (PersistentSceneView(view) && !Unmoved(view))
            {
                view.runner = null;
                ViewDestroyed?.Invoke(view);
                Destroy(view.gameObject);
                return;
            }
            else if (!view.Authored)
            {
                Destroy(view.gameObject);
                return;
            }
            if (view != null) ViewUnbound?.Invoke(view);
        }

        void OnDisable()
        {
            if (borrowed != 0) { disableAfterRead = true; return; }
#if PURR_HAS_CONSOLE_PANEL
            Ends(DestroyConsole);
#endif
            if (waitingNow)
            {
                // No game began: nothing to end but the network's own hold on what it hears
                waitingNow = false;
                dedicatedConnect = dedicatedSeenActive = false;
                pendingConnect = null;
                waitingNetwork = null;
                if (networkNow != null && (!(networkNow is UnityEngine.Object went) || went != null)) Ends(() => networkNow.Stop(this));
                if (current == this) current = null;
                return;
            }
            UnityEngine.SceneManagement.SceneManager.sceneLoaded -= SceneLoaded;
            UnityEngine.SceneManagement.SceneManager.sceneUnloaded -= SceneUnloaded;
            if (firstHeld) LetWake(false); // Unity loads no scene after one that waits
            if (current == this) Ends(() => LocalServer?.Stop()); // The one it ran for itself: another's starts its own
            Ends(AllHome);
            foreach (var byId in new[] { shown, shownLocal })
            {
                // A copy: what a spawner or a handler does may end a view of these
                foreach (var view in new List<PurrEntity>(byId.Values))
                {
                    if (view != null) Ends(() => EndView(view, byId == shown));
                }
                byId.Clear();
            }
            foreach (var free in pooled.Values)
            {
                foreach (var made in free)
                {
                    if (made != null) Destroy(made);
                }
            }
            pooled.Clear();
            cloneNames.Clear();
            waking.Clear();
            TilesEnd();
            if (poolRoot != null) Destroy(poolRoot.gameObject);
            ForgetCarried();
            if (networkNow != null && embed != IntPtr.Zero)
            {
                // The match ends here, and its goodbyes go out on the network that carried it while there is one
                library.Request(embed, (uint)PurrRequest.Leave, null, 0);
                if (!(networkNow is UnityEngine.Object gone) || gone != null) Ends(() => networkNow.Stop(this));
            }
            else if (networkNow is IConsensusNetwork pending) Ends(() => pending.Stop(this));
            if (embed != IntPtr.Zero) library.Destroy(embed);
            embed = IntPtr.Zero;
            stepping = inputMissed = false;
            stepOwed = 0f;
            givenTickRate = 0;
            PurrPacketMoves.At++;
            inHearing = heardKept = false;
            heardCopy.Read(null, 0);
            if (heardBytes != IntPtr.Zero) Marshal.FreeHGlobal(heardBytes);
            heardBytes = IntPtr.Zero;
            heardRoom = 0;
            settled = false;
            waitingSources.Clear();
            ruleCandidates.Clear();
            shownCount = 0;
            entitiesKept.Free();
            sourcesKept.Free();
            textsKept.Free();
            textsAt = -1;
            ClearRuleSnapshot();
            FreeLiveComponents();
            entitiesWas.Free();
            sourcesWas.Free();
            came.Clear();
            leaving.Clear();
            foreach (var view in liveViews) view.LiveListed = null;
            liveViews.Clear();
            JobFree();
            placedKept.Free();
            placedWhole = false;
            placedEachFrame.Clear();
            offKept.Free();
            activeAll = true;
            activeTurned.Clear();
            FreeCreated();
            Ends(ConsensusStop);
            effectiveProjectKey = "";
            library = null;
            pendingConnect = null;
            dedicatedSeenActive = false;
            if (dedicatedConnect)
            {
                networkNow = waitingNetwork is UnityEngine.Object goneWaiting && goneWaiting == null ? null : waitingNetwork;
                waitingNetwork = null;
                dedicatedConnect = false;
            }
            PhysicsStop();
            Physics2DStop();
            if (current == this)
            {
                current = null;
                Ends(() => Stopped?.Invoke(this));
                Ends(() => AwaitedEnd(true)); // What plain C# asked of the session and no frame took too: the game it asked is over
            }
            else Ends(() => AwaitedEnd(false));
        }

        void OnApplicationPause(bool paused)
        {
            if (embed != IntPtr.Zero) library.Background(embed, (byte)(paused ? 1 : 0));
        }

        void Update()
        {
            if (waitingNow)
            {
                if (networkNow is UnityEngine.Object went && went == null) networkNow = null;
                if (networkNow is IPurrNetworkStart when && when.Start == null) return;
                if (networkNow is IConsensusNetwork { Opens: true } && SceneLoading()) return; // The level its room starts in
                waitingNow = false;
                Begin();
                if (!enabled) return;
            }
#if UNITY_WEBGL && !UNITY_EDITOR
            // The page instantiates the simulation asynchronously. Its empty
            // status before startup is not a consensus disconnect.
            if (networkNow is IConsensusNetwork && schema == null && PurrLibrary.PurrWebLoaded() == 0) return;
#endif
            if (separateThread && PurrLibrary.Steps)
            {
                if (stepLast == null)
                {
                    stepLast = gameObject.AddComponent<PurrStepLast>();
                    stepLast.hideFlags = HideFlags.HideAndDontSave;
                    stepLast.runner = this;
                }
                stepOwed += Time.unscaledDeltaTime;
                if (!StepShown(stepOwed > StepBehindMost)) return;
            }
            else
            {
                Frame(stepOwed + Time.unscaledDeltaTime);
                stepOwed = 0f; // What separateThread owed, where it was turned off
            }
            ConsensusFrame();
            // Manager callbacks may inspect this frame's views, leave or start another room.
            if (embed != IntPtr.Zero && networkNow is IConsensusNetwork consensus) consensus.Applied(this, in statusNow);
            HearSession();
            if (enabled && embed != IntPtr.Zero) PacketsFrame?.Invoke();
#if UNITY_EDITOR
            if (enabled && embed != IntPtr.Zero && separateThread) StepEnded?.Invoke(this);
#endif
            if (!enabled || embed == IntPtr.Zero) return; // A handler may have ended the runner
            if (dedicatedConnect && state != PurrSessionState.Offline) dedicatedSeenActive = true;
            // The network the game started with ended, and the match with it: the game ends too, and the runner
            // waits for the network again, as it did before the first. Two frames after the match went offline,
            // so the game's Disconnected handlers have heard why.
            var startNetwork = dedicatedConnect ? waitingNetwork : networkNow;
            if (startNetwork is UnityEngine.Object deadStart && deadStart == null) startNetwork = null;
            var dedicatedDone = !dedicatedConnect || dedicatedSeenActive || statusNow.reason != 0;
            if (embed != IntPtr.Zero && Application.isPlaying && state == PurrSessionState.Offline
                && dedicatedDone && !HasConnectArgument(arguments)
                && startNetwork is IPurrNetworkStart how && (startNetwork is IConsensusNetwork || how.Start == null))
            {
                if (++endedFrames <= 2) return;
                endedFrames = 0;
                OnDisable();
                OnEnable();
            }
            else endedFrames = 0;
        }

        // Why the last command, value or request did nothing (purr_embed_refused), "" where it was taken: the same string
        // while it's the same
        internal string Refused()
        {
            var unsaid = PurrLocalWriter.Refused;
            PurrLocalWriter.Refused = null;
            if (unsaid != null) return unsaid;
            var why = embed != IntPtr.Zero && schema != null ? library.Refused(embed) : null;
            return why != null ? refusedText.Of(why, 512) : "the game isn't running."; // (A page's hasn't loaded yet)
        }

        StatusText refusedText;

        // Whether the game took a command, and in the Console why it didn't: once a command and reason this Play
        bool Taken(byte taken, string command)
        {
            if (taken != 0) return true;
            var why = Refused();
            if (FirstRefusal(typeof(PurrCommand), command + why)) Debug.LogError($"Purr: {command} wasn't sent: {why}", this);
            return false;
        }

        // ...and a value of the local state: once a type and reason this Play
        void NotTaken(Type type, string what, UnityEngine.Object about)
        {
            var why = Refused();
            if (FirstRefusal(type, why)) Debug.LogError($"Purr: {what} wasn't set: {why}", about);
        }

        // What the match or time travel does now, in the words every engine's windows show (purr_embed_words)
        internal string Words(PurrWords kind) => embed != IntPtr.Zero ? Marshal.PtrToStringUTF8((IntPtr)library.Words(embed, (uint)kind)) ?? "" : "";

        int endedFrames; // Frames run since the network that starts the game said nothing does, the match offline

        /// <summary>How many new builds the running match has switched to without restarting.</summary>
        public int buildsTaken { get; private set; }

        /// <summary>How many new builds made the game start over. The Console says why.</summary>
        public int buildsStartedOver { get; private set; }

        /// <summary>The last message about switching to a new build, or null.</summary>
        public string lastBuildSaid { get; private set; }

        // A runner's first match started in Play, by its flags or by Session.Start(), with no frame of it run yet: the
        // editor's, which goes on from the match the last Play was stopped in where the developer asked for that (PurrResume)
        internal static Action<PurrRunner> Started;

        /// <summary>
        /// Saves the match to bytes you can pass to <see cref="LoadCheckpoint(byte[])"/>. Returns null if it can't.
        /// </summary>
        public byte[] SaveCheckpoint() => SaveCheckpoint(out _);

        /// <summary>
        /// Saves the match to bytes. If it can't, returns null with the reason in <paramref name="said"/>.
        /// </summary>
        public byte[] SaveCheckpoint(out string said)
        {
            said = NoGameRuns;
            if (embed == IntPtr.Zero) return null;
            PurrEmbedCheckpoint made = default;
            uint size = 0;
            var raw = library.CheckpointSaveBytes(embed, &size, &made);
            said = made.said;
            if (raw == null || size == 0) return null;
            var bytes = new byte[size];
            Marshal.Copy((IntPtr)raw, bytes, 0, (int)size);
            return bytes;
        }

        /// <summary>
        /// Restores the match from bytes made by <see cref="SaveCheckpoint()"/>. If the data layout changed, fields are
        /// matched by name.
        /// </summary>
        public bool LoadCheckpoint(byte[] bytes) => LoadCheckpoint(bytes, out _);

        /// <summary>
        /// Restores the match from bytes. If it can't, returns false with the reason in <paramref name="said"/>.
        /// </summary>
        public bool LoadCheckpoint(byte[] bytes, out string said)
        {
            said = NoGameRuns;
            if (embed == IntPtr.Zero) return false;
            PurrEmbedCheckpoint made = default;
            byte done;
            fixed (byte* p = bytes) done = library.CheckpointLoadBytes(embed, p, (uint)(bytes?.Length ?? 0), &made);
            if (done != 0) SavedLoaded();
            said = made.said;
            return done != 0;
        }

        const string NoGameRuns = "no game is running";

        // The match as a file, `folder`/`name`.checkpoint: the world of the server this machine runs, with its
        // layout, its tick and this machine's player (purr_embed_checkpoint_save). False with why in `made.said`: no
        // server here, a name that can't be a file's.
        internal bool SaveMatch(string folder, string name, out PurrEmbedCheckpoint made) => Checkpoint(false, folder, name, out made);

        // The game started again from a match saved so (purr_embed_checkpoint_go): closed, this machine's player the
        // one who saved it, carried over by names where the game's data changed since. False with why in `made.said`,
        // and the game as it was: no such file, a world this build can't carry over, a match asked to be joined.
        internal bool GoOnFrom(string folder, string name, out PurrEmbedCheckpoint made)
        {
            if (!Checkpoint(true, folder, name, out made)) return false;
            SavedLoaded();
            return true; // (With the scenes it was saved with: the start the editor's opened with went with it)
        }

        bool restoringCheckpoint;
        bool savedShows; // This frame is the first that shows the saved match

        // A native program's: a page keeps no files of its own
        bool Checkpoint(bool go, string folder, string name, out PurrEmbedCheckpoint made)
        {
            made = default;
#if !UNITY_WEBGL || UNITY_EDITOR
            if (embed == IntPtr.Zero) return false;
            var folderText = Encoding.UTF8.GetBytes(folder + "\0");
            var nameText = Encoding.UTF8.GetBytes(name + "\0");
            fixed (PurrEmbedCheckpoint* m = &made)
            {
                fixed (byte* f = folderText)
                {
                    fixed (byte* n = nameText) return (go ? library.CheckpointGo(embed, f, n, m) : library.CheckpointSave(embed, f, n, m)) != 0;
                }
            }
#else
            return false;
#endif
        }

        // What the game and its host said since the last frame (purr_embed_log_next) into Unity's Console, each line of
        // the type its weight is. With no C# stack, which would be the runner's own: a game's line comes with where it
        // was said, the line under it as a stack's would be, which the Console links (SaidAt).
        void Said()
        {
            if (library == null) return;
            PurrEmbedSaid one;
            while (library.LogNext(embed, &one) != 0)
            {
                var text = Encoding.UTF8.GetString(one.text, (int)one.size);
                if (one.line != 0) text += SaidAt(Marshal.PtrToStringUTF8((IntPtr)one.file), (int)one.line);
                if (one.kind == PurrLogKind.Reloaded || one.kind == PurrLogKind.StartedOver) // A new build of the game
                {
                    if (one.kind == PurrLogKind.Reloaded) buildsTaken++;
                    else buildsStartedOver++;
                    lastBuildSaid = text;
                }
                // The editor says what is quiet in the Scene and Game views (PurrBuild.Notify)
                if (one.weight == PurrSaidWeight.Quiet) continue;
                Debug.LogFormat(one.weight == PurrSaidWeight.Error ? LogType.Error : one.weight == PurrSaidWeight.Warning ? LogType.Warning : LogType.Log,
                    LogOption.NoStacktrace, this, "{0}", text);
            }
        }

        // The line under a game's Debug.Log, from the Purr file and line it was said at: in the editor a link the
        // Console opens, at the C# that wrote the line where the game is C#; in a player the Purr's file and line
        static string SaidAt(string purr, int purrLine)
        {
            if (FindSource != null && FindSource(purr, purrLine, out var file, out var line))
                return $"\n(at <a href=\"{file}\" line=\"{line}\">{file}:{line}</a>)";
            return $"\n(at {purr}:{purrLine})";
        }

        // The runner's part of a frame in Unity's Profiler: the game's own frame (its session, ticks and views), and
        // the frame's entities shown through their GameObjects
        static readonly global::Unity.Profiling.ProfilerMarker frameMarker = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Frame");
        static readonly global::Unity.Profiling.ProfilerMarker showMarker = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show");
        // The showing's passes, each over every shown entity, for the Profiler and for CrowdTests, which prints them
        // (ShowPasses names them for a reader)
        public static readonly string[] showPasses = { "Find", "Leaving", "Forget", "Place", "Unitys", "Placed", "Active", "Live", "Hear", "Shown" };
        static readonly global::Unity.Profiling.ProfilerMarker showFind = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Find");
        static readonly global::Unity.Profiling.ProfilerMarker showLeaving = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Leaving");
        static readonly global::Unity.Profiling.ProfilerMarker showForget = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Forget");
        static readonly global::Unity.Profiling.ProfilerMarker showPlace = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Place");
        static readonly global::Unity.Profiling.ProfilerMarker showUnitys = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Unitys");
        static readonly global::Unity.Profiling.ProfilerMarker showPlaced = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Placed");
        static readonly global::Unity.Profiling.ProfilerMarker showActive = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Active");
        static readonly global::Unity.Profiling.ProfilerMarker showLive = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Live");
        static readonly global::Unity.Profiling.ProfilerMarker showHear = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Hear");
        static readonly global::Unity.Profiling.ProfilerMarker timeLate = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Shown.Late");
        static readonly global::Unity.Profiling.ProfilerMarker timeWrite = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Shown.Write");
        static readonly global::Unity.Profiling.ProfilerMarker timeNative = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Shown.Native");
        static readonly global::Unity.Profiling.ProfilerMarker timeRead = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Shown.Read");
        static readonly global::Unity.Profiling.ProfilerMarker timeFill = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Shown.Fill");
        static readonly global::Unity.Profiling.ProfilerMarker showShown = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Shown");
        // ...and, where Unity carries the match's network, its two halves around the game's frame
        static readonly global::Unity.Profiling.ProfilerMarker networkMarker = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Network");

        // The stopwatch's ticks the game's own frames took (its simulation and the packet's writing), and its native
        // passes between plain views (ViewPass), while they are timed: a player's, which has none of the markers
        // (Assets/Record/SceneRecord.cs of the identities project)
        internal static bool Timed;
        internal long GameTicks, PassTicks;

        // One frame of the game, `seconds` after the last: Unity's Update calls it.
        internal void Frame(float seconds)
        {
            StepShown(true); // One of separateThread's still on its way
            if (!FrameStarts(seconds, out var width, out var height)) return;
            var started = Timed ? System.Diagnostics.Stopwatch.GetTimestamp() : 0;
            fixed (PurrEmbedInput* p = &input)
            {
                // Where the match's ticks take long, this player's inputs go out before they run
                if (networkNow is IPurrNetworkFlushes && library.FrameFirst(embed, seconds, p, width, height) != 0) FlushNetwork();
                library.Frame(embed, seconds, p, width, height);
            }
            written = false;
            if (Timed) GameTicks += System.Diagnostics.Stopwatch.GetTimestamp() - started;
            FrameEnds();
        }

        // separateThread: Update shows the step that ended, and the next begins once every script had its LateUpdate
        // (PurrStepLast). One that isn't ready leaves what is shown as it is, until the match is StepBehindMost seconds
        // behind: that is waited for.
        const float StepBehindMost = 0.1f;
        bool stepping;
        internal int Steps; // How many began
        float stepOwed; // Seconds since the last step began
        PurrStepLast stepLast;

        // Whether the step on its way has ended and is shown now, `wait`: once it has. True without one
        bool StepShown(bool wait)
        {
            if (!stepping) return true;
            if (embed != IntPtr.Zero && library.FrameReady(embed, (byte)(wait ? 1 : 0)) == 0) return false;
            stepping = false;
            if (embed == IntPtr.Zero) return true;
            frameMarker.Begin();
            FrameEnds();
            return true;
        }

        internal void BeginStep()
        {
            if (!separateThread || waitingNow || embed == IntPtr.Zero) return;
            if (stepping)
            {
                // No step for this frame: the next one is given what it read
                ReadInput();
                missed = input;
                inputMissed = true;
                return;
            }
            var seconds = stepOwed;
            stepOwed = 0f;
            if (!FrameStarts(seconds, out var width, out var height)) return;
            fixed (PurrEmbedInput* p = &input)
            {
                stepping = library.FrameBegin(embed, seconds, p, width, height) != 0;
                if (!stepping) library.Frame(embed, seconds, p, width, height); // The system has no thread for it
            }
            written = false; // What is written from here on isn't in the step's packet
            if (stepping)
            {
                Steps++;
                frameMarker.End();
            }
            else FrameEnds();
        }

        PurrEmbedInput missed;
        bool inputMissed;

        void ReadInput()
        {
            PurrInputReader.Read(ref input, 1f, readFrame != Time.frameCount);
            readFrame = Time.frameCount;
            editInput?.Invoke(ref input);
#if PURR_HAS_CONSOLE_PANEL
            if (ConsoleCapturesInput()) input = default;
            else if (boundKeys != 0) ConsoleShortcuts(ref input);
#endif
            if (inputMissed) PurrInputReader.Add(ref input, ref missed);
            inputMissed = false;
            input.PressedAreHeld();
        }

        // What comes before the game's own part of a frame. False where there's no frame to run
        bool FrameStarts(float seconds, out float width, out float height)
        {
            width = height = 0f;
            if (borrowed != 0) throw new InvalidOperationException("Advance the match after FindAll.Read or CopyTo returns.");
            if (embed == IntPtr.Zero) return false;
            if (networkNow is IPurrNetworkReceive hears)
            {
                networkMarker.Begin();
                hears.Receive();
                networkMarker.End();
                if (!enabled || embed == IntPtr.Zero) return false; // A handler may have ended the runner
            }
            var asks = sessionAsked.Count > 0;
#if UNITY_WEBGL && !UNITY_EDITOR
            // The page's program came since the last frame: its first start is held, for this. What's asked of the session
            // waits for it
            if (schema == null && PurrLibrary.PurrWebLoaded() != 0)
            {
                LoadSchema();
                OpenWithStartScenes();
            }
            asks &= schema != null;
#endif
            SayTakesCodes();
            if (handLoaded.Count > 0) NextStartsWith(); // First, so a Session.Start() after the load has it
            if (asks)
            {
                TakeAsked(); // What plain C# asked of the session since the last frame began
                if (embed == IntPtr.Zero) return false;
            }
            ServerFrame();
            SayMade(seconds);
            ReadInput();
            width = Screen.width;
            height = Screen.height; // The screen the game's views are told of
            if (schema != null)
            {
                Bind();
                if (inputWaits) GiveInputs(null); // What scripts set before the game was there
                SendReads(); // What the frame's packet carries
                if (!correctionSmoothing.Equals(smoothingApplied)) // Equals: a NaN is said once, not each frame
                    library.CorrectionSmoothing(embed, smoothingApplied = correctionSmoothing);
                ApplySingletonComponents(); // Before the frame, so its views see them
                Sampled?.Invoke(this);      // ...what the code asks of the camera and the screen (PurrRunner.Screen.cs)
                BeforeFrame?.Invoke(this);  // ...and what plain C# wrote of a simulated class's [Local] fields
            }
            // The match's network, where Unity carries it: what arrived is read by this frame, and what this frame
            // wrote is sent before anything else, so no datagram waits for another frame
            if (networkNow != null)
            {
                networkMarker.Begin();
                networkNow.BeforeFrame(this);
                networkMarker.End();
            }
            frameMarker.Begin();
            if (checkBuildRequested)
            {
                checkBuildRequested = false;
                library.ReloadCheck(embed);
            }
            ApplyProfiling();
            return true;
        }

        // ...and after it: what it said, and what the match shows
        void FrameEnds()
        {
            Count();
            frameMarker.End();
            Authenticate();
            if (networkNow != null)
            {
                networkMarker.Begin();
                networkNow.AfterFrame(this);
                networkMarker.End();
            }
            Said();
            fixed (PurrEmbedStatus* p = &statusNow) library.Status(embed, p);
            if (embed == IntPtr.Zero) return;
            SayTestRelay();
            if (state == PurrSessionState.Connected) matchHad = true;
            if (handLoaded.Count > 0 && (statusNow.consensus == 0 || matchHad)) SayHandLoaded();
            fixed (PurrTravel* p = &travelNow) library.Travel(embed, p);
            FollowQuit();
            uint size = 0;
            var bytes = library.View(embed, &size);
            frames++;
            MovePacket();
            if (!packet.Read(bytes, size))
            {
                Show(false);
                return;
            }
            if (schema == null || packet.SchemaHash != schema.Hash) LoadSchema(); // A new build of the game came in
            else TakeSent();
            if (schema == null || packet.SchemaHash != schema.Hash)
            {
                if (!schemaWarned) Debug.LogWarning("Purr: the game and its schema don't match. Build the game again.", this);
                schemaWarned = true;
                Show(false);
                return;
            }
            schemaWarned = false;
            if (statusNow.startHeld != 0) OpenWithStartScenes(); // A start of the frame's, or a build's that started over
            if (mapSeen != MapSerial) FollowMap();
            Bind();
            Show(true);
        }

        void FollowQuit()
        {
            if (statusNow.quit == 0 || quitHeard) return;
            quitHeard = true;
            if (quitAsked != null)
            {
                quitAsked();
                return;
            }
#if UNITY_EDITOR
            UnityEditor.EditorApplication.isPlaying = false;
#else
            Application.Quit();
#endif
        }

        // Shows the packet's entities, making and letting go of GameObjects as they come and go.
        void Show(bool read)
        {
            using var showing = showMarker.Auto();
            inHearing = heardKept = false;
            showFind.Begin();
            var count = read ? packet.EntityCount : 0;
            // A checkpoint starts a fresh local session. Its loopback can show no match before the saved
            // world arrives. Look up by identity through that first world, including views with no previous row.
            savedShows = false;
            if (restoringCheckpoint)
            {
                settled = false;
                restoringCheckpoint = statusNow.server != 0 && (!read || !packet.InMatch);
                savedShows = !restoringCheckpoint;
            }
            // The last frame's entities, each shown by the object that showed it: none is looked up again
            var carry = false;
            var same = read && SameEntities(count, out carry);
            var found = false; // A row nothing showed got its GameObject
            // The frame's entities are not the last frame's, and each object was carried from the row it showed to
            // the row its entity has now (PurrRunner.Carry.cs): the passes below go to what came, went or differs
            var carried = false;
            settled = false;
            carriedWhole = false;
            if (!same) entitiesMoved++;
            came.Clear();
            leaving.Clear();
            if (same)
            {
                FollowScenes(count, true, read);
                var looked = Lookups;
                if (waitingSources.Count != 0)
                {
                    var left = 0;
                    for (var k = 0; k < waitingSources.Count; k++)
                    {
                        var row = waitingSources[k];
                        if (ViewOf(row) != null) continue;
                        waitingSources[left++] = row;
                    }
                    waitingSources.RemoveRange(left, waitingSources.Count - left);
                }
                var ruled = (views.Count != 0 || rulesDirty) && RetryRules(count, count, false);
                found = ruled || came.Count != 0;
                if (found) entitiesMoved++;
                Lookups = looked;
            }
            else
            {
                Finds++;
                carried = carry && CarriesRows && mapAside == null && Carry(count);
            }
            if (!same && !carried)
            {
                // Every entity's object looked up by its handle: the first frame, and one after something made what
                // the last one found untrue
                foreach (var view in shown.Values)
                {
                    view.Seen = false;
                    view.Row = -1;
                }
                foreach (var view in shownLocal.Values)
                {
                    view.Seen = false;
                    view.Row = -1;
                }
                if (byRow.Length < count) byRow = new PurrEntity[Math.Max(count, byRow.Length * 2)];
                for (var i = 0; i < count; i++) byRow[i] = null;
                shownCount = count;
                FollowScenes(count, false, read);
                waitingSources.Clear();
                for (var i = 0; i < count; i++)
                {
                    if (ViewOf(i) == null) WaitForSource(i);
                }
                KeepRules(read);
            }
            showFind.End();
            // The objects of scenes going whose entities stay, out of them before Unity unloads them (Scene.Keep)
            if (scenesGoing.Count > 0) KeepStaying(count);
            // A late join can first see a kept object in a scene the previous match left.
            if (scenesLeft.Count > 0 && !menuWaits) SettleLeft();
            if (menuScenes.Count > 0) SettleMenu();
            // A GameObject made for an entity may hold components nothing read till now (its prefab's): the frame's
            // packet is written again with them, so they're its entity's values from its first frame
            if (read && SendReads()) Reread();
            if (packet.EntityCount < count) return; // A packet that didn't read again: the next frame's shows
            // The frame's events are heard from here to the end (HeardPacket): a line shown once of an entity the
            // packet hasn't is played while its GameObject is still that entity's (PurrRunner.Shown.cs)
            inHearing = read;
            showLeaving.Begin();
            if (read) ViewsLeaving?.Invoke(this);
            showLeaving.End();
            showForget.Begin();
            if (carried) Left(); // The ones a carried frame found without an entity
            else if (!same || found)
            {
                Forget(shown); // (With the last frame's entities none went; one found has its room made here)
                Forget(shownLocal);
            }
            showForget.End();
            showPlace.Begin();
            if (carried) PlaceCarried(count);
            else PlaceAll(count, same && !found);
            showPlace.End();
            showUnitys.Begin();
            // Each GameObject on its entity's layer, before Awake and Unity's queries see it
            LayerPlaced(count, same && !found);
            ObstaclesPlaced(count, same && !found); // Unity's obstacles as the match has its own (PurrRunner.Obstacles.cs)
            LinksPlaced(count, same && !found); // ...and its links (PurrRunner.Links.cs)
            TilesPlaced(count, same && !found); // ...its Tilemaps with the match's tiles (PurrRunner.Tiles.cs)
            PhysicsPlaced(); // Unity's colliders where the simulation put them (PurrRunner.Physics.cs)
            Physics2DPlaced(); // ...and its 2D colliders (PurrRunner.Physics2D.cs)
            if (!same || found || count != shownWas)
                ShownMoved(count, carried && !carriedWhole ? carriedBelow : 0);
            AnimatorsPlaced?.Invoke(this); // Each PurrAnimator's bones in the match's pose (PurrAnimatorsShown)
            WheelsPlaced?.Invoke(this); // Each wheel's mesh on its suspension, steered and turning (PurrWheelsShown)
            showUnitys.End();
            showPlaced.Begin();
            ViewsPlaced?.Invoke(this);
            showPlaced.End();
            if (madeWhole.Count > 0) PartsGone();
            if (waking.Count > 0 || remade.Count > 0) Wake();
            showActive.Begin();
            // Each GameObject on or off as its entity is (PurrRunner.Active.cs)
            ActivePlaced(count, same && !found, carried && !carriedWhole);
            // A scene's objects whose entities never came, off, once a frame has shown the scene
            if (read && scenesToSettle.Count > 0) SettleShown();
            showActive.End();
            AnimatorsAwake?.Invoke(this);
            showLive.Begin();
            Live(count);
            LiveSingletons(read);
            LiveSingletonComponents(read);
            showLive.End();
            showHear.Begin();
            if (read) Hear(count);
            showHear.End();
            showShown.Begin();
            WorkDone?.Invoke(this); // What awaited a [Worker] whose result is back goes on (PurrRunner.Work.cs)
            if (read) ViewsShown?.Invoke(this); // The lines kept true, and the others shown once
            timeLate.Begin();
            if (read) AfterViews?.Invoke(this); // What they asked of the game for this frame (PurrAnimatorsShown.Late)
            timeLate.End();
            showShown.End();
            if (laterCount > 0) AskLater();
            inHearing = heardKept = false;
            settled = read; // (A GameObject destroyed in this very Show said so before here: its entity went)
        }

        // Moves ShownSerial where the frame's entities are not shown by the GameObjects the last frame's were, row for
        // row: a reference compared for each entity, in a frame that already found each one's GameObject by its handle.
        // The rows before `from` are known to be the last frame's (a carried frame's).
        void ShownMoved(int count, int from)
        {
            var moved = count != shownWas;
            if (byRowWas.Length < byRow.Length) Array.Resize(ref byRowWas, byRow.Length);
            for (var i = count; i < shownWas; i++) byRowWas[i] = null;
            shownWas = count;
            for (var i = from; i < count; i++)
            {
                var view = byRow[i];
                if (ReferenceEquals(view, byRowWas[i])) continue;
                byRowWas[i] = view;
                moved = true;
            }
            if (moved) shownSerial++;
        }

        // Lets go of the GameObjects of the entities in `byId` the packet hasn't: gone, or a local entity no rule shows now
        void Forget(Dictionary<PurrEntityId, PurrEntity> byId)
        {
            gone.Clear();
            // Room for every entity there, made in the frame that brought more than any before (and made their
            // GameObjects): a frame that lets more go at once than any before, as one of many ticks can, grows nothing
            if (gone.Capacity < byId.Count) gone.Capacity = Math.Max(byId.Count, gone.Capacity * 2);
            foreach (var pair in byId)
            {
                if (!pair.Value.Seen) gone.Add(pair.Key);
            }
            foreach (var id in gone)
            {
                var view = byId[id];
                // A kept scene object has no scene left to find it in. Leave it at Row = -1 until ViewOf
                // checks the saved entity and source, or Forget releases it if the saved world lacks it.
                if (restoringCheckpoint && byId == shown && view != null && PersistentSceneView(view)) continue;
                byId.Remove(id);
                Release(view);
            }
        }

        int liveFrame;

        // Each shown entity's components into its GameObject's PurrComponents (Packages/dev.purrnet.cheetah.generated's), one made
        // where it has none, before scripts' Update reads them; one whose component the entity no longer has goes. Only
        // with components generated from the schema of the build running, whose values they lay out.
        void Live(int count)
        {
            if (count == 0 || !live) return;
            liveFrame++;
            for (var b = 0; b < liveComponents.Length; b++) LiveOf(b, count);
            // With each row's component the last frame's and none come, no entity lost one
            if (!liveMoved && liveStaleAt == sentSerial) return;
            liveStaleAt = sentSerial;
            liveMoved = false;
            for (var b = 0; b < liveComponents.Length; b++)
            {
                var kept = liveComponents[b].byRow;
                for (var r = 0; r < liveComponents[b].rows; r++)
                {
                    var component = kept[r];
                    if (ReferenceEquals(component, null) || ReferenceEquals(component.Beside, null)) continue;
                    var view = component.Beside;
                    if (view.LiveSeenAt != liveFrame)
                    {
                        view.LiveSeenAt = liveFrame;
                        view.LiveSeen = 0;
                    }
                    if (component.LiveFrame != liveFrame) view.LiveSeen++;
                    component.LiveFrame = liveFrame;
                }
            }
            // A component the entity lost: only the GameObjects that hold a Purr component are gone through
            // (liveViews), and only those holding more than the entity has are looked through. One of a type the
            // packet doesn't carry is neither written nor taken away.
            for (var k = liveViews.Count - 1; k >= 0; k--)
            {
                var view = liveViews[k];
                var shows = (uint)view.Row < (uint)count && ReferenceEquals(byRow[view.Row], view);
                if (!ReferenceEquals(view.runner, this) || view.LiveCount == 0 || (!shows && view == null))
                {
                    // Let go, without a component now, or destroyed: listed again as it next holds one here
                    view.LiveListed = null;
                    liveViews[k] = liveViews[liveViews.Count - 1];
                    liveViews.RemoveAt(liveViews.Count - 1);
                    continue;
                }
                if (!shows) continue;
                if (view.LiveUnreadAt != sentSerial) view.CountUnread(this, sentSerial);
                var seen = view.LiveSeenAt == liveFrame ? view.LiveSeen : 0;
                if (seen + view.LiveUnread != view.LiveCount) view.DropStale(liveFrame, this);
            }
        }

        // The shown GameObjects that hold a Purr component (PurrEntity.AddLive lists one as it gets its first): what
        // Live goes through for a component its entity lost, where it went through every shown object
        readonly List<PurrEntity> liveViews = new List<PurrEntity>();

        bool liveMoved = true; // A row has another component than when Live last looked for one lost, or an object got one
        int liveStaleAt = -1;  // The sentSerial it last looked at

        // Moves as an object gets a Purr component, or starts showing another entity with those it has, and as one is
        // changed in the Inspector: the next frame asks each what it was last written from
        int liveBound;

        internal void LiveChanged() => liveBound++;

        internal void LiveHeld(PurrEntity view)
        {
            liveMoved = true;
            liveBound++;
            if (ReferenceEquals(view.LiveListed, this)) return;
            view.LiveListed = this;
            liveViews.Add(view);
        }

        // A data-only component needs no Unity components, even when its values change each frame.
        // Compare only its entity indices while the same rows have the same views. On a shown section
        // the first view ends the search, with no snapshot to maintain.
        bool AllUnshown(ref LiveComponent binding, int count, uint* entities, int n)
        {
            var bytes = (long)n * sizeof(uint);
            if (binding.unshownSerial == shownSerial && binding.unshownCount == count
                && binding.unshownEntities.Is((byte*)entities, bytes))
            {
                LiveUnshownSkips++;
                return true;
            }
            LiveRowVisits += n;
            for (var r = 0; r < n; r++)
            {
                var e = entities[r];
                if (e >= (uint)count || ReferenceEquals(byRow[e], null)) continue;
                if (binding.unshownEntities.Held >= 0) binding.unshownEntities.Free();
                return false;
            }
            binding.unshownSerial = shownSerial;
            binding.unshownCount = count;
            binding.unshownEntities.Keep((byte*)entities, bytes);
            return true;
        }

        // A component's rows into the components the last frame's went into (LiveComponent.held), where they are other
        // bytes or `whole`: false where the components have to be looked for
        bool RowsHeld(ref LiveComponent binding, int count, uint* entities, byte* values, uint stride, int n, bool whole)
        {
            var stamp = packet.Stamp((uint)binding.type);
            if (!binding.held || binding.heldSerial != shownSerial || binding.heldCount != count || binding.heldDestroyed != PurrComponent.Destroyed
                || binding.heldBound != liveBound || !binding.heldEntities.Is((byte*)entities, (long)n * sizeof(uint), stamp))
            {
                return false;
            }
            LiveHeldPasses++;
            if (!whole && binding.was.Stamped(stamp)) return true;
            Reading++; // A reader: the packet isn't written again under it
            try { LiveStored += Changed(binding.byRow, values, binding.was.At, stride, n, whole, packet); }
            finally { Reading--; }
            binding.was.Stamp(stamp); // Each row that differed was kept as it was written
            return true;
        }

        const int LiveBlock = 64; // How many rows are compared at once, by one call of the machine's own compare

        // Writes and keeps the rows that differ from the ones kept, or all of them, and says how many components it wrote.
        // By itself, with nothing of the runner's read in the loop: IL2CPP keeps in memory what a method with a try has in
        // hand, and asks at each use whether a class's statics are made
        int Changed(PurrComponent[] kept, byte* values, byte* was, uint stride, int n, bool whole, PurrPacket packet)
        {
            var stored = 0;
            for (var from = 0; from < n; from += LiveBlock)
            {
                var end = from + LiveBlock < n ? from + LiveBlock : n;
                var bytes = (end - from) * (long)stride;
                // A first row that differs says the block does: where every row changes, no block is compared
                if (!whole && RowBytes.Same(values, was, stride) && global::Unity.Collections.LowLevel.Unsafe.UnsafeUtility.MemCmp(values, was, bytes) == 0)
                {
                    values += bytes;
                    was += bytes;
                    continue;
                }
                for (var r = from; r < end; r++, values += stride, was += stride)
                {
                    if (!whole && RowBytes.Same(values, was, stride)) continue;
                    var component = kept[r];
                    if (!ReferenceEquals(component, null))
                    {
                        component.ReadLive(values, null, packet, this);
                        stored++;
                    }
                    RowBytes.Keep(was, values, stride);
                }
            }
            return stored;
        }

        // Rows of some tens of bytes, which a call of the machine's own compare or copy would take longer to be made for
        // than to compare or copy
        static class RowBytes
        {
            [MethodImpl(MethodImplOptions.AggressiveInlining)]
            public static bool Same(byte* a, byte* b, uint size)
            {
                uint at = 0;
                for (; at + 8 <= size; at += 8) if (*(ulong*)(a + at) != *(ulong*)(b + at)) return false;
                for (; at < size; at++) if (a[at] != b[at]) return false;
                return true;
            }

            [MethodImpl(MethodImplOptions.AggressiveInlining)]
            public static void Keep(byte* to, byte* from, uint size)
            {
                uint at = 0;
                for (; at + 8 <= size; at += 8) *(ulong*)(to + at) = *(ulong*)(from + at);
                for (; at < size; at++) to[at] = from[at];
            }
        }

        // Moves as the packet's texts and lists (its STRINGS section whole) are other bytes than they were: looked at
        // once a packet, and only where something that holds one asks
        static int textsSerial;
        int textsAt = -1;
        Kept textsKept;

        internal int TextsSerial()
        {
            if (textsAt == packetSerial) return textsSerial;
            textsAt = packetSerial;
            var from = packet.Strings(out var size);
            if (!textsKept.Same(from, size)) textsSerial++;
            return textsSerial;
        }

        // Counts the passes that kept a component's rows, of every runner's: a component whose LiveRun is a binding's `run`
        // was in the rows that binding has kept
        static int liveRuns;

        // The packet's rows of the `b`th bound component into its entities' GameObjects' components
        void LiveOf(int b, int count)
        {
            ref var binding = ref liveComponents[b];
            var n = packet.Rows((uint)binding.type, out var stride, out var entities, out var values);
            if (stride != binding.size || (n > 0 && AllUnshown(ref binding, count, entities, n))) n = 0;
            // A section that lost its last view also loses all of its kept components. Let Live drop
            // stale ones exactly as if the section had emptied. Never allocate a slot per data-only row.
            if (n < binding.rows) Array.Clear(binding.byRow, n, binding.rows - n);
            if (n != binding.rows) liveMoved = true;
            binding.rows = n;
            if (n == 0)
            {
                binding.held = false;
                return;
            }
            // Its local fields' section, which each entity's row of is found in
            uint localStride = 0;
            byte* localValues = null;
            var localCount = binding.local >= 0 ? packet.Rows((uint)binding.local, out localStride, out _, out localValues, true) : 0;
            var texts = binding.texts ? TextsSerial() : 0;
            var whole = binding.run == 0 || binding.wasTexts != texts || (binding.refers && binding.wasEntities != entitiesMoved);
            binding.wasTexts = texts;
            binding.wasEntities = entitiesMoved;
            if (localCount == 0 && !binding.assets && RowsHeld(ref binding, count, entities, values, stride, n, whole)) return;
            var held = true;
            var first = values;
            var run = ++liveRuns;
            byte* was = binding.was.At, wasLocal = binding.wasLocal.At;
            var kept = binding.byRow;
            if (kept == null || kept.Length < n)
            {
                Array.Resize(ref kept, Math.Max(n, kept == null ? 4 : kept.Length * 2));
                binding.byRow = kept;
            }
            // Its local fields: each entity's row of its component's local section
            var localRows = localCount > 0 ? RowsOf(binding.local) : null;
            for (var r = 0; r < n; r++, values += stride)
            {
                var e = entities[r];
                var view = e < (uint)count ? byRow[e] : null;
                // The row's last, while it's this view's: a live one's view is alive, as it needs one ([RequireComponent])
                var component = kept[r];
                if (ReferenceEquals(view, null) || ReferenceEquals(component, null) || !ReferenceEquals(component.Beside, view) || component == null)
                {
                    if (!ReferenceEquals(component, null))
                    {
                        liveMoved = true;
                        kept[r] = null;
                    }
                    if (ReferenceEquals(view, null)) continue;
                    component = view != null ? view.Live(binding.kind) : null;
                    if (component == null)
                    {
                        held = false; // Looked for again next frame
                        continue;
                    }
                    kept[r] = component;
                    liveMoved = true;
                }
                if (!component.Woken) held = false; // Destroyed, it would say nothing
                byte* locals = null;
                var localRow = -1;
                if (localRows != null)
                {
                    var row = localRows[e];
                    if ((uint)row < (uint)localCount) locals = localValues + (long)(localRow = row) * localStride;
                }
                // Written where its row, or its local fields', is other bytes than it was last written from
                if (whole || component.LiveRun != binding.run || !RowBytes.Same(values, was + (long)component.LiveRow * stride, stride)
                    || (locals != null && (component.LiveLocalRow < 0 || !RowBytes.Same(locals, wasLocal + (long)component.LiveLocalRow * localStride, localStride))))
                {
                    Reading++; // A reader: the packet isn't written again under it
                    try { component.ReadLive(values, locals, packet, this); }
                    finally { Reading--; }
                    LiveStored++;
                }
                component.LiveRun = run;
                component.LiveRow = r;
                component.LiveLocalRow = localRow;
                // What its fields hold of Unity's, for Purr's views: a match entity's local part's, or a local entity's
                // component's own (all of it this machine's)
                var handed = view.local ? binding.type : binding.local;
                if (binding.assets && handed >= 0)
                {
                    // All of it for an entity it wasn't handed to yet, then what changes
                    assets.Type = handed;
                    assets.Entity = view.entity.Key;
                    assets.All = component.AssetsRun != assetsRun || component.AssetsOf != view.entity.Key || component.AssetsLocal != view.local;
                    component.AssetsRun = assetsRun;
                    component.AssetsOf = view.entity.Key;
                    component.AssetsLocal = view.local;
                    component.WriteAssets(assets);
                }
            }
            var stamp = packet.Stamp((uint)binding.type);
            binding.run = run;
            binding.was.Keep(first, (long)n * stride, stamp);
            binding.wasLocal.Keep(localValues, (long)localCount * localStride);
            binding.held = held;
            if (!held) return;
            binding.heldSerial = shownSerial;
            binding.heldCount = count;
            binding.heldDestroyed = PurrComponent.Destroyed;
            binding.heldBound = liveBound;
            binding.heldEntities.Keep((byte*)entities, (long)n * sizeof(uint), stamp);
        }

        // Says what's read to the embed where that changed, for the packets from here on: true where it's more than the
        // packet in hand carries.
        bool SendReads()
        {
            if (schema == null || embed == IntPtr.Zero) return false;
            CheckRules();
            var viewsHearing = ViewsHearingVersion != null ? ViewsHearingVersion() : 0;
            if (!readsStale && readsSaid && enabledSeen == PurrComponent.EnabledVersion && hearingSeen == PurrHearing.Version
                && viewsHearingSeen == viewsHearing && everythingSeen == readEverything && singletonsSeen == PurrSingletonComponent.Version)
            {
                return false;
            }
            readsStale = false;
            singletonsSeen = PurrSingletonComponent.Version;
            enabledSeen = PurrComponent.EnabledVersion;
            hearingSeen = PurrHearing.Version;
            viewsHearingSeen = viewsHearing;
            everythingSeen = readEverything;
            var types = schema.types.Length;
            var words = (types + 63) >> 6;
            var prefabWords = (schema.prefabs.Length + 63) >> 6;
            var all = words * 2 + prefabWords;
            if (readsNext.Length != all) readsNext = new ulong[all];
            var next = readsNext;
            for (var i = 0; i < words; i++) next[i] = readEverything ? ulong.MaxValue : 0ul;
            for (var i = words; i < all; i++) next[i] = 0ul;
            // The local entities a view rule shows, by the component it names or the prefab they're the root of, and
            // those of a Unity prefab or scene local code spawned or loaded (UnityEngine.Source's): those alone have
            // GameObjects
            foreach (var rule in views)
            {
                if (rule == null || rule.prefab == null) continue;
                var named = schema.TypeIndex(rule.match);
                if (named >= 0 && schema.types[named].kind == "component") next[words + (named >> 6)] |= 1ul << (named & 63);
                var prefab = schema.PrefabIndex(rule.match);
                if (prefab >= 0) next[words * 2 + (prefab >> 6)] |= 1ul << (prefab & 63);
            }
            if (sourceType >= 0) next[words + (sourceType >> 6)] |= 1ul << (sourceType & 63);
            if (!readEverything)
            {
                Mark(next, transformType);
                Mark(next, sourceType);
                foreach (var rule in views)
                {
                    if (rule != null && rule.prefab != null) Mark(next, schema.TypeIndex(rule.match));
                }
                for (var i = 0; i < asked.Length; i++)
                {
                    if (asked[i]) Mark(next, i);
                }
                if (live)
                {
                    for (var b = 0; b < liveComponents.Length; b++)
                    {
                        if (PurrComponent.AnyEnabled(liveComponents[b].kind)) Mark(next, liveComponents[b].type);
                    }
                    for (var i = 0; i < liveEvents.Length; i++)
                    {
                        if ((liveEvents[i].kind != null && PurrHearing.Heard(liveEvents[i].kind)) ||
                            (liveEvents[i].valueKind != null && PurrHearing.Heard(liveEvents[i].valueKind))) Mark(next, i);
                    }
                }
                // Active plain-C# event subscriptions (PurrEvents / SimulatedIdentity.Subscribe)
                ViewsMarkHeard?.Invoke(this, next);
                // A local singleton's component in a scene shows its live values
                foreach (var component in PurrSingletonComponent.Present) Mark(next, schema.TypeIndex(component.PurrName));
            }
            var same = readsSaid && reads.Length == all;
            for (var i = 0; same && i < all; i++) same = reads[i] == next[i];
            if (same) return false;
            readsNext = reads;
            reads = next;
            readsSaid = true;
            fixed (ulong* bits = reads) library.ViewWant(embed, bits, (uint)types, (uint)schema.prefabs.Length);
            if (sentAll || sent.Length != all) return false;
            for (var i = 0; i < all; i++)
            {
                if ((reads[i] & ~sent[i]) != 0) return true;
            }
            return false;
        }

        void Mark(ulong[] bits, int type)
        {
            if ((uint)type < (uint)ownerOf.Length) type = ownerOf[type];
            if (type >= 0 && (type >> 6) < bits.Length) bits[type >> 6] |= 1ul << (type & 63);
        }

        // The packet just read was written with what was last said
        void TakeSent()
        {
            if (!readsSaid)
            {
                if (!sentAll) sentSerial++;
                sentAll = true;
                return;
            }
            var changed = sentAll || sent.Length != reads.Length;
            if (sent.Length != reads.Length) sent = new ulong[reads.Length];
            for (var i = 0; i < reads.Length; i++)
            {
                changed |= sent[i] != reads[i];
                sent[i] = reads[i];
            }
            sentAll = false;
            if (changed) sentSerial++;
        }

        // The frame's packet written again with what's read now, and read: its entities are where they were, and what
        // it had it has. False where the embed couldn't (the next frame's packet has what's read), and while a reader
        // holds the packet's bytes (Reading).
        bool Reread() => Reread(false);

        // ...or, `late`, once the game's [Embed] views ran after the frame's plain C# views (purr_embed_late_views), on
        // the local state they wrote for them (LocalBegin, LocalSend): what those views made is in it. False where none
        // ran.
        internal bool LateViews() => Reread(true);

        // Runs the game's [Embed] views on only `entities[0..count]` without rebuilding the frame's view packet: callers
        // read back only what changed via ReadLocalField, leaving the packet and its rows untouched.
        internal bool LateViews(PurrEntityId* entities, uint count)
        {
            if (embed == IntPtr.Zero) return false;
            return library.LateViews(embed, entities, count, 0) != 0;
        }

        // Between two passes of plain [View]s (PurrViews.Shown): what the plain views wrote of simulated classes'
        // [Local] fields sent (BeforeFrame, as a frame's start sends it), the game's native pass `pass` run on the
        // frame's worlds (purr_embed_view_pass), the packet read again and the classes' fields stored from it
        // (ViewsPlaced), so the next plain views read what the pass wrote. False where it didn't run.
        internal bool ViewPass(uint pass)
        {
            if (Held || embed == IntPtr.Zero) return false;
            timeWrite.Begin();
            BeforeFrame?.Invoke(this);
            if (inHearing && !heardKept) KeepHeard();
            timeWrite.End();
            timeNative.Begin();
            var started = Timed ? System.Diagnostics.Stopwatch.GetTimestamp() : 0;
            var ran = library.ViewPass(embed, pass);
            if (Timed) PassTicks += System.Diagnostics.Stopwatch.GetTimestamp() - started;
            timeNative.End();
            if (ran == 0) return false;
            timeRead.Begin();
            written = false; // Written again from the game's local state, what was written since included
            uint size = 0;
            var bytes = library.View(embed, &size);
            MovePacket();
            var valid = packet.Read(bytes, size) && schema != null && packet.SchemaHash == schema.Hash;
            timeRead.End();
            if (!valid) return false;
            TakeSent();
            timeFill.Begin();
            ViewsPlaced?.Invoke(this);
            timeFill.End();
            return true;
        }

        bool Reread(bool late)
        {
            if (Held || embed == IntPtr.Zero) return false;
            if (inHearing && !heardKept) KeepHeard();
            if ((late ? library.LateViews(embed, null, 0, 1) : library.ViewAgain(embed)) == 0) return false;
            if (late) written = false; // Written again from the game's local state, what was written since included
            uint size = 0;
            var bytes = library.View(embed, &size);
            MovePacket();
            if (!packet.Read(bytes, size) || schema == null || packet.SchemaHash != schema.Hash) return false;
            TakeSent();
            return true;
        }

        // The packet in hand copied before it's written again in the frame's hearing, and its events heard from the
        // copy for the rest of the frame (HeardPacket). Into bytes kept from frame to frame: nothing allocated once
        // they're the packet's size.
        void KeepHeard()
        {
            // Freeze an empty event list too. A later packet must not introduce events
            // into this hearing, and no event values need the original packet's bytes.
            if (packet.HeardCount == 0)
            {
                heardCopy.Read(null, 0);
                heardKept = true;
                return;
            }
            var size = packet.Size;
            var from = packet.Start;
            if (from == null || size == 0 || size > int.MaxValue) return;
            if (heardRoom < size)
            {
                var room = (int)Math.Min(int.MaxValue, Math.Max(size, (long)heardRoom * 2));
                heardBytes = heardBytes == IntPtr.Zero ? Marshal.AllocHGlobal(room) : Marshal.ReAllocHGlobal(heardBytes, (IntPtr)room);
                heardRoom = room;
            }
            Buffer.MemoryCopy(from, (void*)heardBytes, heardRoom, size);
            heardKept = heardCopy.Read((byte*)heardBytes, size);
        }

        // Whether the packet in hand carries the schema's type `type` (a component's or singleton's own, not its local
        // fields')
        internal bool InPacket(int type)
        {
            return sentAll || ((type >> 6) < sent.Length && (sent[type >> 6] >> (type & 63) & 1ul) != 0);
        }

        // What PurrIdentities goes through each frame (ViewsPlaced): the GameObject of each of the packet's entities,
        // null for one that has none, how many of them Show went through, and every GameObject showing a match entity
        internal PurrEntity[] ByRow => byRow;
        internal int ShownCount => shownCount;
        internal int PacketSerial => packetSerial; // Moves as the packet in hand is another one, or written again
        // Moves as an entity of the frame is shown by another GameObject than the last frame's entity at its place
        // was, or by none, and as there are more or fewer of them: while it stays, every GameObject's Row is what it was
        internal int ShownSerial => shownSerial;
        internal Dictionary<PurrEntityId, PurrEntity>.ValueCollection Views => shown.Values;

        // The type named `name` is read from the match from here on, as one a script asked for, with nothing read
        // again now: the frame's packet is written with it where Show next looks (SendReads). Kept by name, so
        // another build's schema reads it too.
        internal void Want(string name)
        {
            if (!askedNames.Add(name) || schema == null) return;
            var type = schema.TypeIndex(name);
            if (type < 0) return;
            asked[ownerOf[type]] = true;
            readsStale = true;
        }

        // Whether the packet in hand carries the values of generated component `kind`: true for a class that isn't the
        // running build's
        internal bool Carries(Type kind)
        {
            return !typeOfKind.TryGetValue(kind, out var type) || InPacket(type);
        }

        // Something reads the schema's type `type`: it's read from the match from here on, and the packet in hand,
        // written again where it hadn't it, has it now. False where it couldn't be written again, or a reader holds the
        // packet's bytes (Reading): the next frame's has it.
        bool Ask(int type)
        {
            if (schema == null || (uint)type >= (uint)asked.Length) return false;
            if (written && !Held)
            {
                // A script wrote local state since the packet in hand was: what's read now has it
                written = false;
                Reread();
            }
            type = ownerOf[type];
            if (!asked[type])
            {
                asked[type] = true;
                askedNames.Add(schema.types[type].name);
                readsStale = true;
            }
            if (InPacket(type)) return true;
            if (Held) return false; // Not tried: a later ask this frame, outside the reader, writes it again
            if (askedAt[type] == packetSerial) return false; // Tried for this packet
            askedAt[type] = packetSerial;
            SendReads();
            return Reread() && InPacket(type);
        }

        /// <summary>
        /// Reads component <typeparamref name="T"/> from the match from now on, even if no GameObject has one yet. For
        /// a component that entities get as the game runs, which a script reads with <c>GetComponent</c>.
        /// </summary>
        public void Read<T>() where T : PurrComponent
        {
            Read(PurrTypes.NameOf(typeof(T)));
        }

        /// <summary>
        /// Reads a component, singleton or event from the match from now on, by its name, like <c>Combat.Health</c>.
        /// False if the running game has none by that name.
        /// </summary>
        public bool Read(string name)
        {
            if (string.IsNullOrEmpty(name)) return false;
            askedNames.Add(name);
            if (schema == null) return false;
            Bind();
            var type = schema.TypeIndex(name);
            if (type < 0) return false;
            type = ownerOf[type];
            var had = InPacket(type);
            if (!Ask(type) || had || !live) return true;
            for (var b = 0; b < liveComponents.Length; b++)
            {
                if (liveComponents[b].type == type) LiveOf(b, Math.Min(shownCount, packet.EntityCount));
            }
            return true;
        }

        /// <summary>Whether the type with this name is read from the match.</summary>
        public bool Reads(string name)
        {
            var type = schema?.TypeIndex(name) ?? -1;
            return type >= 0 && InPacket(ownerOf[type]);
        }

        readonly Dictionary<Type, PurrSingleton> singletons = new Dictionary<Type, PurrSingleton>();

        // The match's singletons into the PurrSingletons the runner keeps (Get), as its components' go into theirs. Once the
        // match is over the packet has only the one its result ([MatchResult]) is on
        void LiveSingletons(bool read)
        {
            if (!read || !live)
            {
                if (singletons.Count > 0) singletons.Clear();
                return;
            }
            for (var b = 0; b < liveSingletons.Length; b++) ReadSingleton(b);
        }

        // The `b`th bound singleton's value in the packet into the object the runner keeps of it: false where the
        // packet hasn't it
        bool ReadSingleton(int b)
        {
            var binding = liveSingletons[b];
            var values = packet.Singleton((uint)binding.type, out var stride);
            if (values == null || stride != binding.size)
            {
                if (singletons.Count > 0) singletons.Remove(binding.kind); // Read no more
                return false;
            }
            var locals = binding.local >= 0 ? packet.Singleton((uint)binding.local, out _, true) : null;
            if (!singletons.TryGetValue(binding.kind, out var singleton))
            {
                singleton = (PurrSingleton)(binding.make != null ? binding.make() : Activator.CreateInstance(binding.kind));
                singletons[binding.kind] = singleton;
            }
            Reading++; // A reader: the packet isn't written again under it
            try { singleton.ReadLive(values, locals, packet, this); }
            finally { Reading--; }
            if (binding.assets)
            {
                // What a script set of Unity's on it, for Purr's views
                assets.Type = binding.local;
                assets.Entity = default;
                assets.All = singleton.AssetsRun != assetsRun;
                singleton.AssetsRun = assetsRun;
                singleton.WriteAssets(assets);
            }
            return true;
        }

        // The match's singleton `T` this frame, as Purr's views see it: null outside a match, but for the
        // one with its result ([MatchResult]), which stays until the next. Its lists, maps, sets and
        // grids are the ones it had the frame before, filled again: copy what should outlast the frame. A singleton is
        // read from the match once this asked for it: the first time, the frame's packet is written again with it.
        // `T` is a PurrSingleton of purr's C#, or a struct the game's C# declares (one with no class of purr's: its
        // value this frame, zero outside a match). A local singleton of the game's ([Local], a data struct's or the
        // game's own C#'s) is this machine's, which it has in a match or not.
        /// <summary>
        /// The match's singleton <typeparamref name="T"/> this frame. Outside a match it's null, or zero for a struct,
        /// except for the match's result, which stays until the next match. Copy what you want to keep: its lists are
        /// filled again each frame.
        /// </summary>
        public T Get<T>()
        {
            if (typeof(T).IsValueType)
            {
                var type = PurrValue<T>.Index(schema);
                if (type < 0 || !Ask(type)) return default;
                var bytes = packet.Singleton((uint)type, out var stride, PurrValue<T>.Local);
                if (!PurrValue<T>.Holds) return ReadSingletonValue(type, bytes, stride, default(T));
                // The value read before keeps its lists, maps, sets, grids and text, filled again: no garbage each frame
                if (!dataSingletons.TryGetValue(typeof(T), out var held)) dataSingletons[typeof(T)] = held = new PurrKept<T>();
                var kept = (PurrKept<T>)held;
                kept.Value = ReadSingletonValue(type, bytes, stride, kept.Value);
                return kept.Value;
            }
            if (singletons.TryGetValue(typeof(T), out var singleton)) return (T)(object)singleton;
            if (schema != null) Bind();
            if (!live || !singletonOf.TryGetValue(typeof(T), out var b))
            {
                var name = PurrTypes.NameOf(typeof(T)); // Read once a build this C# is of runs
                if (name != null && askedNames.Add(name)) readsStale = true;
                return default;
            }
            if (!Ask(liveSingletons[b].type) || !ReadSingleton(b)) return default;
            return (T)(object)singletons[typeof(T)];
        }

        // A singleton's value of `T`, its local fields ([Local]) from its local part's
        unsafe T ReadSingletonValue<T>(int type, byte* bytes, uint stride, T had)
        {
            var read = PurrValue<T>.Read(schema, bytes, stride, packet, this, had);
            var local = PurrValue<T>.LocalIndex(schema);
            if (local >= 0) read = PurrValue<T>.ReadLocal(packet.Singleton((uint)local, out var localStride, true), localStride, packet, this, read);
            return PurrTold<T>.Tell == null ? read : PurrTold<T>.Tell(this, read);
        }

        readonly Dictionary<Type, object> dataSingletons = new Dictionary<Type, object>(); // Of PurrKept<T>
        readonly Dictionary<Type, PurrHearing> hearing = new Dictionary<Type, PurrHearing>();
        readonly Dictionary<Type, PurrHearing> hearingVerified = new Dictionary<Type, PurrHearing>();

        // What hears the match's event `T` as this machine's local handlers would: each one, as soon as this machine
        // has it (as `local event(Hit hit)` does), which a correction can turn out not to have happened; or once the
        // server confirmed its tick (OnVerified, as `local event(verified Hit hit)`). Before scripts' Update, after the
        // frame's components are live. An entity's PurrEntity.On hears only those sent to it. Each event heard is an
        // object of its own, a handler's to keep. `T` is a PurrEvent of purr's C#, or a struct the game's C# declares,
        // heard as its value (its tick and target aren't in it).
        /// <summary>
        /// Calls <paramref name="heard"/> for each <typeparamref name="T"/> the match sends, right away. A wrong
        /// prediction can call it for an event that didn't happen. For what must be certain, use <c>OnVerified</c>.
        /// </summary>
        public void On<T>(Action<T> heard)
        {
            PurrTypes.ValueEvent<T>();
            PurrHearing.Listen(hearing, heard, true);
        }

        /// <summary>
        /// Calls <paramref name="heard"/> for each <typeparamref name="T"/> the match sends, once it's certain to have
        /// happened.
        /// </summary>
        public void OnVerified<T>(Action<T> heard)
        {
            PurrTypes.ValueEvent<T>();
            PurrHearing.Listen(hearingVerified, heard, true);
        }

        /// <summary>Stops what <c>On</c> began.</summary>
        public void Off<T>(Action<T> heard)
        {
            PurrHearing.Listen(hearing, heard, false);
        }

        /// <summary>Stops what <c>OnVerified</c> began.</summary>
        public void OffVerified<T>(Action<T> heard)
        {
            PurrHearing.Listen(hearingVerified, heard, false);
        }

        // ...each with what was heard of it beside it: its tick, whether it's verified, and its target, which a struct's
        // value hasn't (`On<Bounced>((bounced, heard) => ...)`)
        /// <summary>
        /// Calls <paramref name="heard"/> for each <typeparamref name="T"/> the match sends, right away, with its tick,
        /// its target and whether it's verified.
        /// </summary>
        public void On<T>(Action<T, PurrEventInfo> heard)
        {
            PurrTypes.ValueEvent<T>();
            PurrHearing.Listen(hearing, heard, true);
        }

        /// <summary>
        /// Calls <paramref name="heard"/> for each <typeparamref name="T"/> the match sends, once it's certain to have
        /// happened, with its tick and its target.
        /// </summary>
        public void OnVerified<T>(Action<T, PurrEventInfo> heard)
        {
            PurrTypes.ValueEvent<T>();
            PurrHearing.Listen(hearingVerified, heard, true);
        }

        /// <summary>Stops what <c>On</c> began.</summary>
        public void Off<T>(Action<T, PurrEventInfo> heard)
        {
            PurrHearing.Listen(hearing, heard, false);
        }

        /// <summary>Stops what <c>OnVerified</c> began.</summary>
        public void OffVerified<T>(Action<T, PurrEventInfo> heard)
        {
            PurrHearing.Listen(hearingVerified, heard, false);
        }

        void OnDestroy()
        {
            PurrHearing.Forget(hearing);
            PurrHearing.Forget(hearingVerified);
        }

        // What a handler is told of an event beside its value: `view` shows the entity it was sent to, null for none
        internal static PurrEventInfo Told(in PurrHeard record, PurrEntity view)
        {
            return new PurrEventInfo(record.Tick, record.Verified, view != null ? view.gameObject : null,
                                     new PurrEntityId { birth = record.TargetBirth, lineage = record.TargetLineage });
        }

        // The packet's events to what hears them: the runner's, then the entity's view's. One nothing hears isn't made,
        // and Unity is asked nothing for it (a simulated class's handlers hear theirs elsewhere: PurrViews).
        // From HeardPacket, taken again after each handler: a handler that has the packet written again leaves the
        // frame's events where they were.
        void Hear(int count)
        {
            var heard = HeardPacket.HeardCount;
            if (heard == 0) return;
            for (var i = 0; i < heard; i++)
            {
                var record = HeardPacket.Heard(i);
                if (record.Type >= (uint)liveEvents.Length) continue;
                var binding = liveEvents[record.Type];
                var verified = record.Verified;
                var view = record.HasTarget && record.TargetPlace < (uint)count ? byRow[record.TargetPlace] : null;
                var table = verified ? hearingVerified : hearing;
                if (ReferenceEquals(view, null) && HearLater(i, record.TargetBirth, record.TargetLineage) && record.Again) continue;
                if (binding.valueKind != null)
                {
                    // As its struct (dev.purrnet.cheetah.generated's data struct, or the game's C#'s): its value, boxed once for its
                    // handlers, of any build, as no class of purr's is in between
                    var valueRunners = !record.Again && PurrHearing.Hears(table, binding.valueKind);
                    var valueViews = !ReferenceEquals(view, null) && view.Hears(binding.valueKind, verified) && view != null;
                    var bytes = valueRunners || valueViews ? HeardPacket.HeardValue(record, binding.size) : null;
                    if (bytes != null)
                    {
                        var value = binding.read(schema, bytes, binding.size, HeardPacket, this);
                        var of = Told(record, view);
                        if (valueRunners) PurrHearing.Tell(table, binding.valueKind, value, of, this);
                        if (valueViews && view != null) view.HearValue(binding.valueKind, value, of);
                    }
                }
                if (binding.kind == null || !live) continue;
                var runners = !record.Again && PurrHearing.Hears(table, binding.kind);
                var views = !ReferenceEquals(view, null) && view.Hears(binding.kind, verified) && view != null;
                if (!runners && !views) continue;
                var values = HeardPacket.HeardValue(record, binding.size);
                if (values == null) continue;
                var told = Told(record, view);
                var e = EventOf(binding, values, told);
                if (runners) PurrHearing.Tell(verified ? hearingVerified : hearing, binding.kind, e, told, this);
                if (views && view != null) view.Hear(binding.kind, e, told);
            }
        }

        // An event as an object of its class, from its bytes in the frame's packet
        PurrEvent EventOf(in LiveEvent binding, byte* values, in PurrEventInfo told)
        {
            var e = (PurrEvent)(binding.make != null ? binding.make() : Activator.CreateInstance(binding.kind));
            e.Tick = told.tick;
            e.Verified = told.verified;
            e.TargetEntity = told.targetEntity;
            e.Target = told.target;
            Reading++; // A reader: the packet isn't written again under it
            try { e.ReadLive(values, HeardPacket, this); }
            finally { Reading--; }
            return e;
        }

        // The schema's event type that `kind`, a PurrEvent, is the class of, and its bytes: -1 for one that isn't the
        // running build's
        internal int EventOf(Type kind, out uint size)
        {
            var name = schema != null && PurrTypes.Hash == schema.TypesHash ? PurrTypes.NameOf(kind) : null;
            var index = name != null ? schema.TypeIndex(name) : -1;
            size = index >= 0 ? schema.types[index].size : 0;
            return index;
        }

        internal PurrEvent EventOf(int type, IntPtr values, in PurrEventInfo told) => EventOf(liveEvents[type], (byte*)values, told);

        /// <summary>
        /// The match's entity a GameObject shows this frame. None if it shows none, or one of this machine's local
        /// entities.
        /// </summary>
        public PurrEntityId EntityOf(GameObject shown)
        {
            if (shown == null) return default;
            var view = shown.GetComponent<PurrEntity>();
            return view != null && view.runner == this && view.Row >= 0 && !view.local ? view.entity.id : default;
        }

        /// <summary>
        /// The local entity a GameObject shows this frame. None if it shows none, or an entity of the match.
        /// </summary>
        public PurrLocalEntityId LocalEntityOf(GameObject shown)
        {
            if (shown == null) return default;
            var view = shown.GetComponent<PurrEntity>();
            return view != null && view.runner == this && view.Row >= 0 && view.local ? view.entity.localId : default;
        }

        /// <summary>The GameObject that shows an entity of the match this frame, or null.</summary>
        public GameObject GameObjectOf(PurrEntityId entity)
        {
            return !entity.IsNull && shown.TryGetValue(entity, out var view) && view != null && view.Row >= 0 ? view.gameObject : null;
        }

        /// <summary>The GameObject that shows a local entity of this machine this frame, or null.</summary>
        public GameObject GameObjectOf(PurrLocalEntityId entity)
        {
            var key = new PurrEntityId { birth = entity.birth, lineage = entity.lineage };
            return !entity.IsNull && shownLocal.TryGetValue(key, out var view) && view != null && view.Row >= 0 ? view.gameObject : null;
        }

        // The view of the packet's entity `row`, made or found the first time it's seen: by its UnityEngine.Source if it
        // has one, else by the view rules. A local entity by the view rules alone, among the local entities'.
        PurrEntity ViewOf(int row)
        {
            if (byRow[row] != null) return byRow[row];
            if (Plains() && SourceOf(row, out var asset, out var node) && ShownByNone(map, asset, node)) return null;
            var entity = packet.Entity(row);
            var byId = entity.local ? shownLocal : shown;
            PurrEntity lost = null;
            Lookups++;
            if (byId.TryGetValue(entity.Key, out var view) && view != null && !Same(view, row))
            {
                // Made for what the entity was: the GameObject is that prefab's
                byId.Remove(entity.Key);
                Release(view);
                view = null;
            }
            else if (!ReferenceEquals(view, null) && view == null)
            {
                // Destroyed by a script or with its scene, and its entity is still there: another is made for it
                lost = view;
                byId.Remove(entity.Key);
                Release(view);
            }
            if (view == null)
            {
                if (makingRow == row) return null; // Its parents loop back to it
                var outer = makingRow;
                makingRow = row;
                view = Make(entity, row);
                makingRow = outer;
                if (view == null)
                {
                    if (!ReferenceEquals(lost, null)) SayLost(lost, row);
                    return null;
                }
                view.runner = this;
                view.CollectLive();
                byId[entity.Key] = view;
                view.entity = entity;
                var unitys = UnitysPhysics(view); // UnityOnlyPhysics', or a Rigidbody's of Unity's own: left as it is
                PhysicsBound(view, unitys); // Its colliders as the mirror has them (PurrRunner.Physics.cs)
                Physics2DBound(view, unitys); // ...and its 2D colliders (PurrRunner.Physics2D.cs)
                ViewBound?.Invoke(view);
                if (!entity.local && networkNow is IPurrNetworkViews shows) shows.Bound(this, view);
            }
            view.entity = entity;
            view.Row = row;
            view.Seen = true;
            byRow[row] = view;
            came.Add(view);
            return view;
        }

        // Whether `view` shows the packet's entity `row` as what it was made for: its UnityEngine.Source is the same, or
        // the view rule that shows it. The ticks run again can spawn another prefab under a handle
        bool Same(PurrEntity view, int row)
        {
            SourceOf(row, out var asset, out var node);
            SourceIn(view);
            return asset == view.SourceAsset && node == view.SourceNode && (view.Rule < 0 || StillRules(view, row));
        }

        // A plain GameObject the match never had elsewhere than its file: nothing of it is the match's to destroy
        static bool Unmoved(PurrEntity view) => view.Plain && !view.PlainMoved && !view.KeptAcross;

        bool PersistentSceneView(PurrEntity view) =>
            view.KeptAcross || view.Authored && view.gameObject.scene.name == "DontDestroyOnLoad" && SourceIn(view) is { scene: true };

        // Whether a scene is open and a match may have it again
        bool Stays(UnityEngine.SceneManagement.Scene scene) =>
            scene.IsValid() && scene.isLoaded && !sceneUnloads.Contains(scene) && !scenesKept.Contains(scene);

        // Lets go of an entity's GameObject: a scene's, or one in a prefab's instance, hidden till its entity's back;
        // one made from a prefab, to the spawner, the pool or destroyed.
        void Release(PurrEntity view)
        {
            if (!ReferenceEquals(view, null) && view.Rule >= 0) RuledBy(view, -1);
            if (!ReferenceEquals(view, null) && view.Stand != null) StandLeft(view);
            if (view == null)
            {
                // Destroyed already: with its root's entity, its scene, or by a script. Its classes show nothing now
                if (!ReferenceEquals(view, null)) ViewDestroyed?.Invoke(view);
                return;
            }
            if (view.JobAt >= 0 && jobValid) JobDropAt(view.JobAt); // No job writes it from here (PurrRunner.Jobs.cs)
            if (!view.local && networkNow is IPurrNetworkViews shows) shows.Unbound(this, view);
            view.Waking = false;
            view.Row = -1;
            view.runner = null;
            if (noneOutside.Count > 0 && SourceIn(view) is { scene: true }) noneOutside.Clear(); // It can be another entity's now
            view.Placed = false; // Where it goes from here isn't where the runner put it
            view.PlacedUnder = null;
            view.Posed = false;
            // Kept from a scene that went (KeepStaying), or by plain C#'s DontDestroyOnLoad: no copy of its scene is its
            // home now. While the scene it is from is open, it waits for that scene's next match where it is, as the
            // others do in it (OutsideGo). A scene's object alone: one inside a prefab's instance is in DontDestroyOnLoad
            // where its instance is (the runner's own scene, say), and goes with its instance to the pool
            if (PersistentSceneView(view) && !Unmoved(view) && (view.KeptAcross || !Stays(view.FromScene)))
            {
                if (!view.KeptAcross && running && sceneUnloads.Contains(view.FromScene)) SayKeptAlone(view);
                var last = view.HomeInstance;
                strays.Remove(view);
                ViewDestroyed?.Invoke(view);
                Destroy(view.gameObject);
                if (last != null) PartCame(last);
                return;
            }
            // Its classes are told it shows none once it's asleep: their OnDisable still knows which entity it was. One
            // destroyed isn't told at all, so its OnDisable and OnDestroy know too.
            if (view.Authored)
            {
                if (view.Plain) PlainGone(view);
                else view.gameObject.SetActive(false);
                var instance = view.HomeInstance;
                if (ComeHome(view, false))
                {
                    Home(view);
                    ViewUnbound?.Invoke(view);
                }
                else
                {
                    strays.Remove(view);
                    ViewDestroyed?.Invoke(view);
                    Destroy(view.gameObject);
                }
                if (instance != null) PartCame(instance);
                return;
            }
            if (PartsAway(view)) return; // Let go once they're back (PurrRunner.Parents.cs)
            LetGo(view);
        }

        // ...one made from a prefab, with every part of its instance in it
        void LetGo(PurrEntity view)
        {
            homesIn.Remove(view.transform);
            var from = view.MadeFrom;
            if (from != null && spawner != null)
            {
                Home(view);
                spawner.Release(from, view.gameObject);
                if (view != null) ViewUnbound?.Invoke(view);
                else ViewDestroyed?.Invoke(view);
                return;
            }
            if (from != null && pool)
            {
                view.gameObject.SetActive(false);
                Home(view);
                view.transform.SetParent(PoolRoot(), false);
                if (!pooled.TryGetValue(from, out var free)) pooled[from] = free = new Stack<GameObject>();
                free.Push(view.gameObject);
                ViewUnbound?.Invoke(view);
                return;
            }
            ViewDestroyed?.Invoke(view);
            Destroy(view.gameObject);
        }

        // Where the pool's GameObjects are kept, and where a new one is made: inactive, so nothing under it wakes
        Transform PoolRoot()
        {
            if (poolRoot == null)
            {
                var root = new GameObject("Purr pool");
                root.SetActive(false);
                poolRoot = root.transform;
                poolRoot.SetParent(transform, false);
            }
            return poolRoot;
        }

        // The views made this frame whose GameObjects are still asleep (Wake)
        readonly List<PurrEntity> waking = new List<PurrEntity>();

        // What Instantiate calls a copy of `prefab`, and simulated code's GameObject.Find finds it by
        string CloneName(GameObject prefab)
        {
            if (!cloneNames.TryGetValue(prefab, out var name)) cloneNames[prefab] = name = prefab.name + "(Clone)";
            return name;
        }

        readonly Dictionary<GameObject, string> cloneNames = new Dictionary<GameObject, string>();

        // The view of a GameObject of `prefab` for an entity: the spawner's, one the pool kept, or a new one. The
        // runner's own is asleep (inactive, under the pool's root) until Show has placed it and told its classes
        // their entity: its Awake and OnEnable then see both, as Unity's own run only as it wakes. A spawner's is the
        // spawner's to wake.
        PurrEntity MakeFrom(GameObject prefab, PurrEntityRow entity)
        {
            GameObject made = null;
            var asleep = spawner == null;
            if (spawner != null) made = spawner.Make(prefab);
            else if (pooled.TryGetValue(prefab, out var free))
            {
                while (made == null && free.Count > 0) made = free.Pop(); // One a scene's unloading took is null
                if (made != null) made.name = CloneName(prefab); // A script may have renamed it for the last entity
            }
            if (made == null)
            {
                made = Instantiate(prefab, PoolRoot());
                made.SetActive(false);
            }
            var view = Ensure<PurrEntity>(made);
            view.Authored = false;
            view.MadeFrom = prefab;
            view.Waking = asleep;
            if (asleep) waking.Add(view);
            return view;
        }

        // The prefabs' instances made this frame, whose parts may not all be in the match: one it destroyed before this
        // machine joined, or before the instance was made again, is off, as it is where it was seen going
        readonly List<PurrEntity> madeWhole = new List<PurrEntity>();

        void PartsGone()
        {
            foreach (var view in madeWhole)
            {
                if (view == null || !ReferenceEquals(view.runner, this) || SourceIn(view) is not { scene: false } a) continue;
                for (var node = 1; node < a.nodes.Length; node++)
                {
                    var part = FoundIn(view.transform, a.nodes[node]);
                    if (part == null || part.TryGetComponent<PurrEntity>(out var its) && ReferenceEquals(its.runner, this) && its.Row >= 0) continue;
                    HideNode(a, node, part.gameObject); // MakeView turns it on should its entity come back
                }
            }
            madeWhole.Clear();
        }

        // Wakes what was made for this frame's entities, now that each is placed: a GameObject that left the packet
        // meanwhile was let go, and stays asleep.
        void Wake()
        {
            for (var i = 0; i < waking.Count; i++)
            {
                var view = waking[i];
                if (view == null || !view.Waking) continue;
                view.Waking = false;
                if (!EntityOff(view.Row)) view.gameObject.SetActive(true); // One that is off wakes as it's turned on
            }
            waking.Clear();
            foreach (var part in remade)
            {
                if (part.Value && part.Key != null) part.Key.SetActive(true); // No entity's, with one in it
            }
            remade.Clear();
        }

        PurrEntity Make(PurrEntityRow entity, int row)
        {
            var view = MakeView(entity, row);
            if (view == null) return null;
            SourceOf(row, out view.SourceAsset, out view.SourceNode);
            view.SourceMap = map;
            view.PlacedAt = -1;
            view.Placed = false;
            view.PlacedUnder = null;
            view.Posed = false;
            view.ActiveKnown = false; // (PurrRunner.Active.cs)
            if (view.MadeFrom != null && !view.Authored && view.SourceNode == 0 && SourceIn(view) is { scene: false, nodes: { Length: > 1 } }) madeWhole.Add(view);
            return view;
        }

        PurrEntity MakeView(PurrEntityRow entity, int row)
        {
            if (!SourceOf(row, out var asset, out var node))
            {
                var rule = RuleFor(entity, row);
                if (rule < 0) return null;
                var shows = MakeFrom(views[rule].prefab, entity);
                RuledBy(shows, rule);
                return shows;
            }
            var a = map.Of(asset);
            var path = a != null && (uint)node < (uint)a.nodes.Length ? a.nodes[node] : null;
            if (path == null) return null; // A build the map isn't of yet
            Transform found;
            UnityEngine.SceneManagement.Scene from = default; // The scene open here that it's an object of
            var carried = false; // Made from a copy of the scene's (PurrRunner.Carried.cs), or of the prefab's part
            var asleep = false; // A part of an instance that is yet to wake, which it isn't under
            var loose = false; // A prefab's part under no instance of it, or under another's
            if (a.scene)
            {
                // A scene's own GameObject, where the scene is open
                from = SceneOf(row, asset);
                found = FoundInScene(from, path);
                if (found != null && Another(found, path)) found = null;
                if (found == null && !entity.local) found = Outside(from, path, row); // (PurrRunner.Outside.cs)
                // One that left its scene, which this machine may never have had, or has again with another in it
                if (!entity.local && (found == null || a.carried.Length > 0) && LeftItsScene(row, asset))
                {
                    if (found != null && TakenByAnother(found, entity, asset, node)) found = null;
                    if (found == null)
                    {
                        found = Carried(entity, asset, a, node, out carried);
                        from = default;
                    }
                }
            }
            else if (node == 0)
            {
                // A prefab's root entity: an instance of it, with the GameObjects its other entities show through. Once
                // the match's scene is there: what its Awake finds is that scene's, not the one a joined match replaces
                if (!entity.local && FirstSceneComing()) return null;
                var prefab = PrefabOf(a.guid);
                if (prefab == null)
                {
                    Debug.LogWarning($"Purr: the match spawned {a.path}, which isn't in this build. Build the player again.", this);
                    return null;
                }
                return MakeFrom(prefab, entity);
            }
            else
            {
                // Inside an instance of its prefab: the one made for the entity of its prefab's root above it. One the match
                // took out from under it has none (PurrRunner.Outside.cs), nor has one put under another's in place of its own
                var root = RootOver(row, asset);
                var instance = root >= 0 ? ViewOf(root) : null;
                if (root >= 0 && instance == null) return null;
                found = instance != null ? PartOf(instance, path) : null;
                if (root < 0 || found != null && found.TryGetComponent<PurrEntity>(out var its) && its.Row >= 0 && ReferenceEquals(its.runner, this) && its.entity.Key != entity.Key)
                {
                    found = Loose(entity, row, asset, a, node, out carried, out asleep);
                    loose = true;
                }
                if (asleep) found.gameObject.SetActive(false);
            }
            if (found == null) return null;
            var view = Ensure<PurrEntity>(found.gameObject);
            view.Authored = true;
            view.Path = path;
            view.FromScene = from;
            if (from.IsValid()) ShowedIn(from, path, found);
            if (carried) view.KeptAcross = true;
            view.Plain = a.Plain(node) >= 0;
            view.PlainMoved = carried || loose;
            view.PlainStill = false;
            if (remade.Remove(found.gameObject) || carried || asleep)
            {
                view.Waking = true;
                waking.Add(view);
            }
            else if (!found.gameObject.activeSelf && !EntityOff(row) && (!view.Plain || view.PlainHidden)) found.gameObject.SetActive(true);
            view.PlainHidden = false;
            return view;
        }

        // The first rule an entity matches, by its place among them: -1 for none
        int RuleFor(PurrEntityRow entity, int row)
        {
            var prefabName = entity.hasPrefab && entity.prefab < schema.prefabs.Length ? schema.prefabs[entity.prefab] : null;
            for (var i = 0; i < views.Count; i++)
            {
                var rule = views[i];
                if (rule == null || rule.prefab == null || string.IsNullOrEmpty(rule.match)) continue;
                if (rule.match == prefabName) return i;
                var type = schema.TypeIndex(rule.match);
                if (type >= 0 && RowOf(type, row) >= 0) return i; // Asked for, where a rule's new
            }
            return -1;
        }

        // Before the simulation first writes a GameObject's Transform: where its prefab or its scene had it
        static void Leave(PurrEntity view, Transform moved)
        {
            PhysicsMoved(view);
            Physics2DMoved(view);
            if (view.Moved) return;
            view.Moved = true;
            moved.GetLocalPositionAndRotation(out view.HomeAt, out view.HomeTurn);
            view.HomeSize = moved.localScale;
        }

        // A GameObject let go is back where its prefab or its scene had it. The next entity it shows may have no
        // Transform (purrc keeps the one a GameObject offers only where the game's code can reach it, and the same
        // prefab spawned at two places of the code can differ), and such an entity is where Unity's files put it.
        static void Home(PurrEntity view)
        {
            MirrorHome(view); // Its colliders the game's code switched (PurrRunner.Colliders.cs)
            LayerHome(view); // ...its layer (PurrRunner.Layers.cs)
            ObstacleHome(view); // ...its obstacle (PurrRunner.Obstacles.cs)
            LinkHome(view); // ...its links (PurrRunner.Links.cs)
            TilesHome(view); // ...and its tiles (PurrRunner.Tiles.cs)
            if (!view.Moved) return;
            view.Moved = false;
            view.PlainMoved = false;
            view.transform.SetLocalPositionAndRotation(view.HomeAt, view.HomeTurn);
            view.transform.localScale = view.HomeSize;
        }

        // Purr's Transform, where the entity has one: its local placement under its parent's GameObject. An entity
        // with none is never written: its GameObject stays where its prefab or its scene put it under its Unity
        // parent, and moves with an ancestor that has one through Unity's own hierarchy.
        // A GameObject of Unity's scene or prefab instance stays where its file has it in Unity's hierarchy while its
        // entity is under the parent its file gave it: its placement is Purr's under its parent entity's, through the
        // GameObjects between them. Once the match gives it another parent it is that one's child in Unity too, and is
        // back where its file has it as the match puts it back (PurrRunner.Parents.cs). Its parent is placed first.
        void Place(PurrEntity view, int row)
        {
            if (view.PlacedAt == frames) return;
            Place(view, row, PlaceValue(row));
        }

        // The Transform of the packet's entity `row` as the frame's objects are placed, or null where it has none
        byte* PlaceValue(int row)
        {
            if (placeValues == null) return null;
            if (!placeTabled)
            {
                placeTable = RowsOf(transformType);
                placeTabled = true;
            }
            var r = placeTable != null ? placeTable[row] : -1;
            return r >= 0 ? placeValues + (long)r * placeStride : null;
        }

        // Places the frame's objects. A frame whose entities are the last frame's (`quiet`) holds the packet's
        // Transforms against the last frame's where they lie, and goes to an object only for a row that differs: a
        // crowd that stands costs one comparison of the section, or none where the packet says it is the last one's
        // (PurrPacket.Stamp), and one object in it that moves costs its own write and the comparisons of the rows
        // beside it. Any other frame goes through every object.
        void PlaceAll(int count, bool quiet)
        {
            placeTable = null;
            placeTabled = false;
            placeValues = null;
            placeStride = 0;
            if (count == 0)
            {
                JobEnd(false);
                placedWhole = false;
                return;
            }
            placeEntities = packet.Entities;
            uint* rowEntities = null;
            var n = transformType >= 0 ? packet.Rows((uint)transformType, out placeStride, out rowEntities, out placeValues) : 0;
            if (n == 0) placeValues = null;
            var head = n > 0 ? placeValues - (byte*)rowEntities : 0; // The rows' entities, before their values
            var size = n > 0 ? head + (long)n * placeStride : 0;
            if (quiet && placedWhole && size == placedKept.Held)
            {
                var kept = placedKept.At;
                var stamp = n > 0 ? packet.Stamp((uint)transformType) : 0;
                if (size > 0 && !placedKept.Stamped(stamp) && global::Unity.Collections.LowLevel.Unsafe.UnsafeUtility.MemCmp(rowEntities, kept, size) != 0)
                {
                    // The same entities with a Transform, or every object is gone through
                    if (global::Unity.Collections.LowLevel.Unsafe.UnsafeUtility.MemCmp(rowEntities, kept, head) != 0) quiet = false;
                    // By a job where thousands moved (PurrRunner.Jobs.cs), else each by the main thread
                    else if (!JobPlaced(count, n, rowEntities, kept + head, head)) PlaceMoved(count, n, rowEntities, kept + head);
                }
                if (quiet)
                {
                    placedKept.Stamp(stamp); // The rows kept are the frame's now, whichever of them were others
                    jobStable++;
                    StandsSettle();
                    for (var k = 0; k < placedEachFrame.Count; k++)
                    {
                        var row = placedEachFrame[k];
                        var view = byRow[row];
                        if (view != null) Place(view, row);
                    }
                    return;
                }
            }
            JobEnd(false); // While the rows kept are still what each object was written
            placedWhole = false;
            placedEachFrame.Clear();
            placingWhole = true;
            StandsMove(null);
            for (var i = 0; i < count; i++)
            {
                if (byRow[i] != null) Place(byRow[i], i);
            }
            placingWhole = false;
            Placed((byte*)rowEntities, size, n, placeStride);
        }

        // The frame's Transforms are what every shown object was placed by: kept for the next frame's to be held
        // against (`rows`: the section's `n` rows, each's entity and then the values, `size` bytes)
        void Placed(byte* rows, long size, int n, uint stride, bool ordered = false)
        {
            placedKept.Keep(rows, size, n > 0 ? packet.Stamp((uint)transformType) : 0);
            placedRows = n;
            placedStride = stride;
            placedOrdered = ordered || Ordered((uint*)rows, n);
            placedWhole = true;
        }

        // The objects of the rows whose Transform is not the last frame's (`was`: the values kept of it), which are
        // the frame's from here on. Rows are held against each other some at a time, and one at a time only where
        // some of those differ.
        void PlaceMoved(int count, int n, uint* rowEntities, byte* was)
        {
            const int Some = 64;
            var stride = (long)placeStride;
            for (var from = 0; from < n; from += Some)
            {
                var rows = Math.Min(Some, n - from);
                var now = placeValues + from * stride;
                var then = was + from * stride;
                if (global::Unity.Collections.LowLevel.Unsafe.UnsafeUtility.MemCmp(now, then, rows * stride) == 0) continue;
                for (var k = 0; k < rows; k++)
                {
                    var value = now + k * stride;
                    if (SameBytes(value, then + k * stride, stride)) continue;
                    var e = rowEntities[from + k];
                    if (e >= (uint)count) continue;
                    var view = byRow[e];
                    if (view != null) PlaceRow(view, (int)e, value, then + k * stride);
                }
                Buffer.MemoryCopy(now, then, rows * stride, rows * stride);
            }
        }

        // Places the object of a row whose Transform (`value`) is not the one kept of its entity (`last`; null: it
        // had none). An object placed before by its own row, under the parent it has (the caller's to know: a quiet
        // frame's entities are the last frame's, each with the parent it had, and a carried frame placed the ones
        // under another object before it came here): what was written to it is the row kept, so what differs from
        // that is written, with nothing else asked. Any other object goes the long way.
        void PlaceRow(PurrEntity view, int row, byte* value, byte* last)
        {
            if (view.Posed)
            {
                view.PlacedAt = frames;
                return;
            }
            if (last == null || !view.Placed || !view.PlacedRow || view.Stand != null) // (A stand is asked first)
            {
                Place(view, row, value);
                return;
            }
            if (view.PlacedAt == frames) return; // (Placed already: the long way, or as the parent of one that went it)
            view.PlacedAt = frames;
            var went = !Same12(value + transformPosition, last + transformPosition)
                || !Same12(value + transformRotation, last + transformRotation)
                || ((uint*)(value + transformRotation))[3] != ((uint*)(last + transformRotation))[3];
            var grew = !Same12(value + transformScale, last + transformScale);
            if (!went && !grew) return; // (Bytes of the row that aren't its placement)
            Placings++;
            var written = view.Self;
            if (ReferenceEquals(written, null)) written = view.Self = view.transform;
            if (!view.Moved || view.Collides || view.Collides2D) Leave(view, written);
            if (went)
            {
                view.PlacedPosition = *(Vector3*)(value + transformPosition);
                view.PlacedTurn = *(Quaternion*)(value + transformRotation);
                written.SetLocalPositionAndRotation(view.PlacedPosition, view.PlacedTurn);
            }
            if (grew)
            {
                view.PlacedSize = *(Vector3*)(value + transformScale);
                written.localScale = view.PlacedSize;
            }
        }

        // Whether twelve bytes are the same: three floats, as the bits they are
        static bool Same12(byte* a, byte* b)
        {
            return *(ulong*)a == *(ulong*)b && *(uint*)(a + 8) == *(uint*)(b + 8);
        }

        static bool SameBytes(byte* a, byte* b, long size)
        {
            long i = 0;
            for (; i + 4 <= size; i += 4)
            {
                if (*(uint*)(a + i) != *(uint*)(b + i)) return false;
            }
            for (; i < size; i++)
            {
                if (a[i] != b[i]) return false;
            }
            return true;
        }

        // ...with `value`, the entity's Transform in the packet, or null where it has none
        void Place(PurrEntity view, int row, byte* value)
        {
            if (view.PlacedAt == frames) return;
            if (view.JobAt >= 0) RecheckJobViews = true;
            view.PlacedAt = frames;
            var over = ((uint*)(placeEntities + (long)row * PurrPacket.EntityBytes))[6]; // Its parent, among the packet's entities
            var parent = over < (uint)packet.EntityCount ? byRow[over] : null;
            if (parent != null) Place(parent, (int)over);
            else parent = null; // (One that was destroyed is none)
            if (view.Posed)
            {
                // A bone of a PurrAnimator above it, or a wheel's mesh: its Transform is set each frame once every object
                // is placed (PurrAnimatorsShown, PurrWheelsShown), so don't overwrite it with the baked child entity's
                // Transform first
                view.Placed = true;
                view.PlacedRow = false;
                view.PlacedUnder = parent;
                return;
            }
            if (movesScenes && parent == null) AtTop(view, over);
            // The entity's Transform this frame, where it has one. Purr is left-handed, y up, z forward, as Unity: the
            // same numbers
            Vector3 at = default, size = default;
            Quaternion turn = default;
            if (value != null)
            {
                var p = (float*)(value + transformPosition);
                var q = (float*)(value + transformRotation);
                var s = (float*)(value + transformScale);
                at = new Vector3(p[0], p[1], p[2]);
                turn = new Quaternion(q[0], q[1], q[2], q[3]);
                size = new Vector3(s[0], s[1], s[2]);
            }
            // The simulation's place is the only one a simulated object has ("we dont really need to
            // change the unity position at all, we only need it for the view side"; a view that moves one is refused,
            // PCS0553). So what the runner wrote is what is there, and Unity is asked nothing: an object the simulation
            // didn't move since the last frame costs these comparisons, and one it moved is written without what is
            // there being read first. What moves a simulated object from outside (an Animator on it, a tween, a hand in
            // the Scene view) is not put back until the simulation next moves it.
            if (view.Plain && !view.PlainMoved)
            {
                // A plain GameObject is where Unity's side has it until the match moves it (PurrRunner.Plain.cs)
                view.PlainStill = StillThere(view, over, value != null, at, turn, size);
                if (view.PlainStill) return;
                view.PlainMoved = true;
                standWays++;
            }
            // Under one that is: by where that one is, which is asked once a frame for all in it
            if (view.Stand != null)
            {
                if (value == null || !StandIs(view.Stand, over))
                {
                    StandLeft(view);
                    view.Placed = false;
                }
                else Settle(view.Stand);
            }
            var through = view.Stand != null || Plains() && LeftAlone(over);
            if (view.Placed && ReferenceEquals(view.PlacedUnder, parent) && view.PlacedRow == (value != null) && (!through || value == null || view.Stand != null))
            {
                if (value == null) return;
                var went = at.x != view.PlacedPosition.x || at.y != view.PlacedPosition.y || at.z != view.PlacedPosition.z
                    || turn.x != view.PlacedTurn.x || turn.y != view.PlacedTurn.y || turn.z != view.PlacedTurn.z || turn.w != view.PlacedTurn.w;
                var grew = size.x != view.PlacedSize.x || size.y != view.PlacedSize.y || size.z != view.PlacedSize.z;
                if (!went && !grew) return;
                Placings++;
                var written = view.Self;
                if (ReferenceEquals(written, null)) written = view.Self = view.transform;
                if (view.Stand != null && !view.Stand.There) PlaceApart(view, written, at, turn, size);
                else
                {
                    Leave(view, written);
                    if (went) written.SetLocalPositionAndRotation(at, turn);
                    if (grew) written.localScale = size;
                }
                view.PlacedPosition = at;
                view.PlacedTurn = turn;
                view.PlacedSize = size;
                return;
            }
            // Its first frame here, or under another object than the last: Unity is asked where it is
            Placings++;
            view.Placed = false;
            var under = parent != null ? parent.transform : null;
            var moved = view.transform;
            var above = moved.parent;
            if (view.Authored)
            {
                if (through) ReparentThrough(view, moved, over, parent, value != null);
                else Reparent(view, moved, over, parent, value != null);
                above = moved.parent;
            }
            else if (above != under)
            {
                moved.SetParent(under, false);
                above = moved.parent;
                // Out of the pool's root, which is the runner's and outlives scenes: into the scene that's active
                if (under == null && view.Waking)
                {
                    UnityEngine.SceneManagement.SceneManager.MoveGameObjectToScene(view.gameObject, UnityEngine.SceneManagement.SceneManager.GetActiveScene());
                }
            }
            if (movesScenes && under == null && !view.Authored) ToItsScene(moved, over);
            if (value == null)
            {
                // No Transform of the simulation's: where Unity's files have it under its parent, which is settled
                view.Placed = true;
                view.PlacedRow = false;
                view.PlacedUnder = parent;
                return;
            }
            if (through)
            {
                PlaceThrough(view, parent, moved, over, at, turn, size);
                return;
            }
            if (above == under)
            {
                // Written only where it isn't there already: an entity that stays put leaves its Transform, and what
                // Unity keeps by it (static batches, physics, children), untouched
                moved.GetLocalPositionAndRotation(out var wasAt, out var wasTurned);
                if (wasAt.x != at.x || wasAt.y != at.y || wasAt.z != at.z || wasTurned.x != turn.x || wasTurned.y != turn.y
                    || wasTurned.z != turn.z || wasTurned.w != turn.w)
                {
                    Leave(view, moved);
                    moved.SetLocalPositionAndRotation(at, turn);
                }
                var wasSize = moved.localScale;
                if (wasSize.x != size.x || wasSize.y != size.y || wasSize.z != size.z)
                {
                    Leave(view, moved);
                    moved.localScale = size;
                }
                view.Placed = true;
                view.PlacedRow = true;
                view.PlacedUnder = parent;
                view.PlacedPosition = at;
                view.PlacedTurn = turn;
                view.PlacedSize = size;
                return;
            }
            // A scene's or a prefab's object that isn't its parent entity's child in Unity: placed through the objects
            // between them, which Unity or the game may move, so every frame
            if (placingWhole) placedEachFrame.Add(row);
            Leave(view, moved);
            if (under != null)
            {
                at = under.TransformPoint(at);
                turn = under.rotation * turn;
                size = Vector3.Scale(size, under.lossyScale);
            }
            moved.SetPositionAndRotation(at, turn);
            var between = moved.parent != null ? moved.parent.lossyScale : Vector3.one;
            moved.localScale = new Vector3(Divide(size.x, between.x), Divide(size.y, between.y), Divide(size.z, between.z));
        }

        // The project's scenes the match has (their entities' roots, UnityEngine.Source's node 0 of a scene's asset): each
        // root has its own instance of its Unity scene, one open as this started that no other root has, else one loaded
        // beside the others as it comes, unloaded as it goes. A scene the match loads twice is two. Build Settings' first
        // is one, which the match loads as Main starts (purr unity's UnityEngine.Begin). This machine's local code loads
        // them too (local Scene.Load): a local root has an instance of its own the same way, its GameObjects showing its
        // local entities, and the match's roots are claimed first.
        //
        // The match's scenes are Purr's to load. One loaded by hand while this runs, in the editor or
        // by the game's C#, is local: nothing of it goes to the match, and no entity shows through it. One of the match's
        // that something else unloads is loaded again, as the match still has it.
        //
        // A scene whose root went because its match ended is kept for the next match this machine is in, one it
        // starts or one it joins: where that match has the scene, its root shows through the same instance, so the
        // scene's plain objects stay as they are, and its own simulated GameObjects show the new match's entities.
        // One that lost an object the last match showed is the exception, and is loaded again (Whole).
        //
        // Where the network loads scenes (IPurrNetworkScenes: PurrNet's scene module), the match's are loaded and
        // unloaded by it, and the runner shows each through the instance it is told of (SceneCame): a client's
        // comes from its server's doing, before or after the match's root does.
        readonly Dictionary<SceneRoot, int> sceneRoots = new Dictionary<SceneRoot, int>(); // This frame's roots, and their assets
        readonly Dictionary<SceneRoot, UnityEngine.SceneManagement.Scene> sceneOf = new Dictionary<SceneRoot, UnityEngine.SceneManagement.Scene>();
        // Begun, for roots, in order, each with Unity's own loading of it (null where a network loads it)
        readonly List<(SceneRoot root, string path, AsyncOperation loading)> sceneLoads = new List<(SceneRoot, string, AsyncOperation)>();
        readonly HashSet<UnityEngine.SceneManagement.Scene> sceneUnloads = new HashSet<UnityEngine.SceneManagement.Scene>(); // Scenes this unloads
        readonly HashSet<UnityEngine.SceneManagement.Scene> scenesStarted = new HashSet<UnityEngine.SceneManagement.Scene>(); // Open as this started
        readonly List<SceneRoot> scenesGone = new List<SceneRoot>();
        readonly HashSet<string> scenesMissing = new HashSet<string>(); // Scenes a player's build hasn't, said once a match
        readonly List<string> scenesOpen = new List<string>(); // What the editor has open as this started
        // With a network that loads scenes (IPurrNetworkScenes): the scenes it loaded and unloaded on the machine that
        // runs the match, till the match is told (UnityEngine.OpenScene, CloseScene), and the roots whose scenes it
        // unloaded, which aren't loaded again while the match still has them
        readonly List<SceneTold> scenesTold = new List<SceneTold>();
        readonly HashSet<SceneRoot> scenesClosing = new HashSet<SceneRoot>();
        // Scenes it unloaded there that no root had yet: the match may have been told of one, or start with it, and its
        // root comes some ticks later, to be closed and not loaded. Till the tick `until`, 0 before the match has any:
        // a root that comes later is the match's own load
        readonly List<(int asset, uint until)> scenesOut = new List<(int, uint)>();
        const uint SceneOutTicks = 60;

        // A scene's root entity, the match's or one of this machine's local entities: the two worlds' handles are
        // namespaces of their own
        readonly struct SceneRoot : IEquatable<SceneRoot>
        {
            readonly PurrEntityId key;
            public readonly bool local;

            public SceneRoot(PurrEntityRow entity)
            {
                key = entity.Key;
                local = entity.local;
            }

            public bool Equals(SceneRoot other) => key == other.key && local == other.local;
            public override bool Equals(object other) => other is SceneRoot root && Equals(root);
            public override int GetHashCode() => key.GetHashCode() * 2 + (local ? 1 : 0);
            public static bool operator ==(SceneRoot a, SceneRoot b) => a.Equals(b);
            public static bool operator !=(SceneRoot a, SceneRoot b) => !a.Equals(b);
        }

        // The tests' switch: off, a scene the match has stays one that is loading, for as many frames as they want
        internal bool LoadsScenes = true;

        // `same`: the frame's entities are the last frame's, each with the UnityEngine.Source it had, and so are
        // the scenes' roots among them. `read`: the frame has a packet.
        void FollowScenes(int count, bool same, bool read)
        {
            if (sourceType < 0 || mapAside != null) return;
            // The match the frame shows, -1 for none: another than the roots were of says the match ended, whatever
            // frames came between (PurrEmbedStatus.match counts the matches: Leave and Start in one frame end one)
            var match = read && state == PurrSessionState.Connected ? statusNow.match : -1;
            var ended = match != scenesMatch;
            if (ended && scenesMatch >= 0) scenesOut.Clear();
            scenesMatch = match;
            if (!same)
            {
                sceneRoots.Clear();
                if (count > 0 && sourcesOrdered)
                {
                    // The Sources' own rows, which are in the entities' order: the entities without one are not asked
                    var n = packet.Rows((uint)sourceType, out var stride, out var entities, out var values);
                    for (var k = 0; k < n; k++)
                    {
                        var value = values + k * (long)stride;
                        if (*(int*)(value + sourceNode) != 0 || entities[k] >= (uint)count) continue;
                        var asset = *(int*)(value + sourceAsset);
                        var a = map.Of(asset);
                        if (a != null && a.scene) sceneRoots[new SceneRoot(packet.Entity((int)entities[k]))] = asset;
                    }
                }
                else
                {
                    for (var i = 0; i < count; i++)
                    {
                        if (!SourceOf(i, out var asset, out var node) || node != 0) continue;
                        var a = map.Of(asset);
                        if (a != null && a.scene) sceneRoots[new SceneRoot(packet.Entity(i))] = asset;
                    }
                }
            }
            // What the match, or this machine's local code, had and has no more
            scenesGone.Clear();
            foreach (var pair in sceneOf)
            {
                if (!sceneRoots.ContainsKey(pair.Key)) scenesGone.Add(pair.Key);
            }
            var loads = networkNow as IPurrNetworkScenes;
            foreach (var root in scenesGone)
            {
                var scene = sceneOf[root];
                sceneOf.Remove(root);
                // Its match ended: kept for the next, unless a network that loads scenes has them (its own doing)
                if (ended && loads == null && scene.IsValid() && scene.isLoaded && !sceneUnloads.Contains(scene))
                {
                    scenesStarted.Remove(scene); // Only TakeLeft hands it on, as it asks if it's whole
                    scenesLeft.Add((scene, root.local));
                    continue;
                }
                // A tick this machine guessed took it (a restart, say): kept till the server has that tick
                if (!ended && !root.local && statusNow.verifiedTick < statusNow.predictedTick && scene.IsValid() && scene.isLoaded)
                {
                    scenesHeld.Hold(root, scene, statusNow.predictedTick);
                    continue;
                }
                Going(scene);
            }
            if (scenesHeld.Count > 0) SettleHeld(ended);
            if (scenesClosing.Count > 0) scenesClosing.RemoveWhere(root => !sceneRoots.ContainsKey(root));
            // One beside others goes before what comes is loaded; the last of the match's, once that is on its way
            var shows = loads != null;
            foreach (var root in sceneOf.Keys) shows |= !root.local;
            if (shows) UnloadGoing();
            // What it has that's not shown yet: the match's first, so a scene open as this started is the match's where
            // both have it
            for (var pass = 0; pass < 2; pass++)
            {
                foreach (var pair in sceneRoots)
                {
                    if (pair.Key.local != (pass == 1) || sceneOf.ContainsKey(pair.Key) || Loading(pair.Key)) continue;
                    if (scenesClosing.Contains(pair.Key) || !LoadsScenes || menuWaits) continue; // (A menu is still up)
                    var path = map.Of(pair.Value).path;
                    var open = TakeLeft(path, pair.Key.local); // What the last match left
                    // A plain menu already open belongs to this machine. A simulated load of
                    // that asset gets its own copy, just as when the menu opened after startup.
                    if (!open.IsValid() && (loads != null || HasSceneObjects(map, pair.Value))) open = Unclaimed(path);
                    if (open.IsValid())
                    {
                        sceneOf[pair.Key] = open;
                        scenesToSettle.Add(open);
                        continue;
                    }
                    if (!pair.Key.local && TakeOut(pair.Value))
                    {
                        scenesClosing.Add(pair.Key);
                        scenesTold.Add(new SceneTold { asset = pair.Value });
                        continue;
                    }
                    // The match's are the network's to load where it loads scenes: here, or on the server, whose
                    // doing reaches this machine (SceneCame). A local root's are this machine's own.
                    if (!pair.Key.local && loads != null && loads.Load(this, path, out var theirs))
                    {
                        if (theirs) sceneLoads.Add((pair.Key, path, null));
                        continue;
                    }
                    if (TakesLoad(pair.Key, path)) continue;
                    var loading = LoadScene(path);
                    if (loading == null) continue;
                    sceneLoads.Add((pair.Key, path, loading));
                }
            }
            HoldFirst();
            KeptForNone();
            UnloadGoing();
            if ((ended && statusNow.server == 0 || savedShows) && match >= 0 && loads == null)
                LeavingOnJoin(map, scenesStarted, sceneOf.Values, scenesLeft, scenesGoing);
            if (scenesTold.Count > 0) TellScenes();
            if (scenesOut.Count > 0 && match >= 0) AgeOut();
        }

        // Whether the network unloaded the scene `asset` before the root that now comes: said once
        bool TakeOut(int asset)
        {
            for (var i = 0; i < scenesOut.Count; i++)
            {
                if (scenesOut[i].asset != asset) continue;
                scenesOut.RemoveAt(i);
                return true;
            }
            return false;
        }

        void AgeOut()
        {
            for (var i = scenesOut.Count - 1; i >= 0; i--)
            {
                var (asset, until) = scenesOut[i];
                if (until == 0) scenesOut[i] = (asset, statusNow.predictedTick + SceneOutTicks);
                else if (statusNow.predictedTick > until) scenesOut.RemoveAt(i);
            }
        }

        // A join before the first solo frame, or a saved match loaded in no match, never claimed the startup scene. After the incoming roots have
        // claimed theirs, treat the remaining simulated scenes just like the ones a solo match left. Keep them
        // available through MakeView and KeepStaying. A plain menu and a network's own scenes stay out of this.
        internal static void LeavingOnJoin(PurrUnityMap map, HashSet<UnityEngine.SceneManagement.Scene> started,
            ICollection<UnityEngine.SceneManagement.Scene> claimed,
            List<(UnityEngine.SceneManagement.Scene scene, bool local)> left, List<UnityEngine.SceneManagement.Scene> going)
        {
            foreach (var scene in started)
            {
                if (!scene.IsValid() || !scene.isLoaded || claimed.Contains(scene)) continue;
                if (HasSceneObjects(map, AssetOfScene(map, scene.path))) left.Add((scene, false));
            }
            foreach (var (scene, local) in left)
            {
                if (!local && scene.IsValid() && scene.isLoaded && !going.Contains(scene)) going.Add(scene);
            }
        }

        // A scene whose root went, unloaded in this frame: its objects whose entities stay are kept first (KeepStaying)
        void Going(UnityEngine.SceneManagement.Scene scene)
        {
            if (scene.IsValid() && scene.isLoaded && !scenesGoing.Contains(scene)) scenesGoing.Add(scene);
            scenesStarted.Remove(scene); // No other root's from here
            toUnload.Add(scene);
        }

        readonly List<UnityEngine.SceneManagement.Scene> toUnload = new List<UnityEngine.SceneManagement.Scene>();

        void UnloadGoing()
        {
            foreach (var scene in toUnload) Unload(scene);
            toUnload.Clear();
        }

        // Scenes whose match roots went in a tick this machine predicted, with that tick: a guess the server undoes (a
        // restart from a tick that didn't go so) takes its copy back, rather than a third loading while the second
        // does. Each goes once the server has its tick (PurrEmbedStatus.verifiedTick), or its match ends (HeldScenes).
        readonly HeldScenes<SceneRoot> scenesHeld = new HeldScenes<SceneRoot>();

        // Made once, so a frame with a scene held makes nothing
        Func<SceneRoot, bool> heldBack;
        Action<SceneRoot, UnityEngine.SceneManagement.Scene> heldRestore;
        Action<UnityEngine.SceneManagement.Scene> heldGoing;

        void SettleHeld(bool ended) =>
            scenesHeld.Settle(ended, statusNow.verifiedTick, heldBack ??= HeldBack, heldRestore ??= HeldRestore, heldGoing ??= Going);

        // Whether the match has no scene of its own shown yet and one is loading, or the one it takes the place of is
        // still going: a match just joined, or LoadScene's next one. What it spawned waits those frames, so what its
        // Awake finds is the scene that stays. (One loaded beside others holds nothing up.)
        bool FirstSceneComing()
        {
            if (menuWaits) return true;
            if (placeTaken != 0)
            {
                if (sceneUnloads.Count > 0 && Time.frameCount < placeTaken) return true;
                placeTaken = 0;
            }
            return FirstLoads();
        }

        int placeTaken; // The frame by which the scenes the match's first took the place of are gone, 0 for none going

        bool HeldBack(SceneRoot root) => sceneRoots.ContainsKey(root) && !sceneOf.ContainsKey(root);

        void HeldRestore(SceneRoot root, UnityEngine.SceneManagement.Scene scene)
        {
            sceneOf[root] = scene;
            scenesToSettle.Add(scene);
        }

        // Scenes unloaded this frame, whose objects whose entities stay are moved out first (KeepStaying)
        readonly List<UnityEngine.SceneManagement.Scene> scenesGoing = new List<UnityEngine.SceneManagement.Scene>();

        // A scene's object whose entity stays as its scene goes, Scene.Keep's (simulated code's DontDestroyOnLoad): to
        // Unity's DontDestroyOnLoad, as Unity keeps it, where the match has it at the top. One under another entity's
        // object goes where that one does. So does an instance of a prefab that woke in the scene: in a game that keeps
        // or moves none, to the scene that is active next.
        void KeepStaying(int count)
        {
            foreach (var view in shown.Values)
            {
                if (view == null || view.Row < 0 || view.Row >= count || !ReferenceEquals(byRow[view.Row], view)) continue;
                if (!scenesGoing.Contains(view.gameObject.scene)) continue;
                var entity = packet.Entity(view.Row);
                if (entity.hasParent && !IsScene((int)entity.parent)) continue;
                if (view.transform.parent != null) view.transform.SetParent(null, true);
                // At the top of another scene the match moved it to: that one's
                if (entity.hasParent && sceneOf.TryGetValue(new SceneRoot(packet.Entity((int)entity.parent)), out var its)
                    && its.IsValid() && its.isLoaded && !scenesGoing.Contains(its))
                {
                    UnityEngine.SceneManagement.SceneManager.MoveGameObjectToScene(view.gameObject, its);
                    view.KeptAcross = view.Authored; // (A prefab's instance goes to the pool as any)
                    continue;
                }
                var active = UnityEngine.SceneManagement.SceneManager.GetActiveScene();
                if (!view.Authored && !movesScenes && active.isLoaded && !scenesGoing.Contains(active) && !scenesKept.Contains(active))
                {
                    UnityEngine.SceneManagement.SceneManager.MoveGameObjectToScene(view.gameObject, active);
                    continue;
                }
                DontDestroyOnLoad(view.gameObject);
                view.KeptAcross = view.Authored;
            }
            scenesGoing.Clear();
        }

        // Scenes claimed for roots, settled once a frame has shown them: their objects whose entities never came (a
        // copy a manager destroyed as it woke, an object a joined match had destroyed before) are switched off, as the
        // runner switches one off whose entity goes. One whose entity comes later is switched on as it's shown (MakeView).
        readonly List<UnityEngine.SceneManagement.Scene> scenesToSettle = new List<UnityEngine.SceneManagement.Scene>();

        void SettleShown()
        {
            foreach (var scene in scenesToSettle)
            {
                if (!scene.IsValid() || !scene.isLoaded || map == null) continue;
                var a = map.Of(AssetOfScene(scene.path));
                if (a == null) continue;
                for (var node = 1; node < a.nodes.Length; node++)
                {
                    var found = FoundInScene(scene, a.nodes[node]);
                    if (found == null) found = Outside(scene, a.nodes[node], -1); // One its own Awake kept
                    if (found == null || !found.gameObject.activeSelf) continue;
                    if (found.TryGetComponent<PurrEntity>(out var view) && view.showing) continue;
                    HideNode(a, node, found.gameObject);
                }
            }
            scenesToSettle.Clear();
        }

        // A scene of the match's loaded by hand while this machine is in a match (SceneManager.LoadScene in plain C#):
        // a copy of this machine's, which no root claims and the runner leaves alone. Said once
        // a scene, with what to write to load it in the match.
        readonly HashSet<string> handLoadsSaid = new HashSet<string>();
        readonly List<UnityEngine.SceneManagement.Scene> handLoaded = new List<UnityEngine.SceneManagement.Scene>(); // Since the last frame

        // Scenes with simulated objects loaded by hand while this machine is in no match (a menu loads the next level): the
        // next match it starts starts with them, beside what's still open of the ones it would have started with. Nothing
        // starts by it: that's the game's Session, or the level's own runner (OnEnable). Not on a network that says when
        // the game starts: PurrNet's scenes are said to the match by it (SceneCame).
        // Nor while the game's first match waits for its Consensus room (the start flags'), which has its scenes
        void NextStartsWith()
        {
            if (schema == null || map == null || networkNow is IPurrNetworkStart || networkNow is IPurrNetworkScenes || waitingNetwork is IPurrNetworkStart) return;
            PurrEmbedStatus now;
            library.Status(embed, &now);
            if ((now.consensus != 0 && startsItself && !matchHad) || now.startHeld != 0 || (PurrSessionState)now.state != PurrSessionState.Offline) return;
            List<string> scenes = null;
            foreach (var scene in handLoaded)
            {
                if (!scene.IsValid() || !scene.isLoaded || scenesStarted.Contains(scene)) continue;
                if (!HasSceneObjects(map, AssetOfScene(scene.path))) continue;
                scenes ??= StillOpen();
                if (!scenes.Contains(scene.path)) scenes.Add(scene.path);
                scenesStarted.Add(scene); // For the match's root of it to take (Unclaimed)
            }
            handLoaded.Clear();
            if (scenes == null) return;
            startScenes = scenes;
            if (now.consensus != 1) return;
            Request(PurrRequest.Start); // The room asked for before the level: one with it, in its place
            Request(PurrRequest.Open);
        }

        // The scenes the next match would have started with, of those still open for it to take
        List<string> StillOpen()
        {
            var open = new List<string>();
            foreach (var path in startScenes)
            {
                foreach (var scene in scenesStarted)
                {
                    if (scene.path != path || !scene.IsValid() || !scene.isLoaded || sceneUnloads.Contains(scene)) continue;
                    open.Add(path);
                    break;
                }
            }
            return open;
        }

        // Scenes the match of the runner this one took the place of left, for the first scene that loads to end (Begin)
        readonly List<UnityEngine.SceneManagement.Scene> scenesLeftBefore = new List<UnityEngine.SceneManagement.Scene>();

        bool matchHad; // This game has been in a match since it was created
        bool startsItself; // ...which it was created with: its start flags' or its Arguments'

        void SayHandLoaded()
        {
            foreach (var scene in handLoaded)
            {
                if (scene.IsValid() && scene.isLoaded) HandLoaded(scene);
            }
            handLoaded.Clear();
        }

        void HandLoaded(UnityEngine.SceneManagement.Scene scene)
        {
            if (state == PurrSessionState.Offline || map == null || networkNow is IPurrNetworkScenes || scenesStarted.Contains(scene)) return;
            var asset = AssetOfScene(scene.path);
            if (!HasSceneObjects(map, asset)) return;
            if (scenesMatch < 0 && (statusNow.server == 0 || restoringCheckpoint))
            {
                scenesStarted.Add(scene); // As a match is joined (Session.Join, then LoadScene) or loaded: for its root to take (Unclaimed)
                return;
            }
            if (state != PurrSessionState.Connected) return;
            foreach (var had in sceneOf.Values)
            {
                if (had == scene) return;
            }
            if (handLoadsSaid.Add(scene.path))
                Debug.LogWarning($"Purr: {System.IO.Path.GetFileName(scene.path)} was loaded by hand, and it is one of the match's scenes: this copy is this machine's and shows nothing. To load it in the match, call a [Command] whose body loads it.", this);
        }

        // Scenes whose roots went as their match ended, kept for the next match's roots of them (TakeLeft), with
        // whether a local root had each; and the match the roots in sceneOf are of (PurrEmbedStatus.match), -1 for none
        readonly List<(UnityEngine.SceneManagement.Scene scene, bool local)> scenesLeft = new List<(UnityEngine.SceneManagement.Scene, bool)>();
        int scenesMatch = -1;

        // A scene the last match left at `path`, for a root of the next (a local one's for a local root), or none. One
        // with a hole in it (Whole) is left: a fresh copy takes its place, and it goes as the match shows (SettleLeft)
        UnityEngine.SceneManagement.Scene TakeLeft(string path, bool local)
        {
            for (var i = 0; i < scenesLeft.Count; i++)
            {
                var (scene, wasLocal) = scenesLeft[i];
                if (wasLocal != local || !scene.IsValid() || !scene.isLoaded || scene.path != path || !Whole(scene)) continue;
                scenesLeft.RemoveAt(i);
                return scene;
            }
            return default;
        }

        // Whether a match is on its way, which may take what the last one left: one this machine starts, held for its
        // opening; or, with none showing meanwhile, one it joins or a Consensus room's that opens
        bool MatchComing => statusNow.startHeld == 1 || scenesMatch < 0
            && (statusNow.startHeld != 0 || statusNow.consensus == 1 || state == PurrSessionState.Connecting);

        // What's left that the next match didn't take goes: once a match shows (its first frame has its scenes), or
        // as none is on its way. One that is the only scene loaded, which Unity wouldn't unload, stays the next
        // match's to take until then, or till another scene is loaded (LeftGoAsAnotherComes).
        void SettleLeft()
        {
            if (MatchComing) return;
            var shows = scenesMatch >= 0;
            for (var i = scenesLeft.Count - 1; i >= 0; i--)
            {
                var scene = scenesLeft[i].scene;
                if (!scene.IsValid() || !scene.isLoaded)
                {
                    scenesLeft.RemoveAt(i);
                    continue;
                }
                if (!shows && OnlyLoaded(scene)) continue;
                scenesLeft.RemoveAt(i);
                Unload(scene);
            }
        }

        // No other scene is loaded but those on their way out by this runner's doing
        bool OnlyLoaded(UnityEngine.SceneManagement.Scene scene)
        {
            for (var i = 0; i < UnityEngine.SceneManagement.SceneManager.sceneCount; i++)
            {
                var other = UnityEngine.SceneManagement.SceneManager.GetSceneAt(i);
                if (other != scene && other.isLoaded && !sceneUnloads.Contains(other)) return false;
            }
            return true;
        }

        // A scene loaded while no match is on its way: what's left goes, as a kept scene does (a game's own menu
        // came, say). One the runner loaded for a root is the next match's, which settles what's left itself.
        void LeftGoAsAnotherComes(UnityEngine.SceneManagement.Scene loaded)
        {
            if (MatchComing || scenesMatch >= 0) return;
            foreach (var (scene, _) in scenesLeft)
            {
                if (scene == loaded || !scene.IsValid() || !scene.isLoaded || scenesKept.Contains(scene)) continue;
                OutsideGo(scene);
                scenesKept.Add(scene);
            }
            scenesLeft.Clear();
        }

        // A scene the network loaded or unloaded, and when the match was told: under which build, and after which tick
        struct SceneTold
        {
            public int asset;
            public bool open, said;
            public UnityEngine.SceneManagement.Scene scene;
            public int build;
            public uint tick;
        }

        // What the network's scenes mean for the match, said once this machine is in it: the one that runs it says
        // them, and on any other they are nothing to say. Each is kept until a tick has heard it, which a match that
        // waits for its first player has none of yet, and said again to a build taken meanwhile, which starts without
        // what the last one was sent. (Hearing one twice does nothing more.) As many are on their way at once as a tick
        // takes
        void TellScenes()
        {
            if (embed == IntPtr.Zero || state != PurrSessionState.Connected) return;
            if (statusNow.server == 0)
            {
                scenesTold.Clear();
                return;
            }
            var build = buildsTaken + buildsStartedOver;
            var sent = 0;
            for (var i = 0; i < scenesTold.Count && sent < 16; i++)
            {
                var told = scenesTold[i];
                var again = told.said && told.build != build;
                // Heard, or gone before the match heard that it came
                if (told.said && !again && statusNow.verifiedTick > told.tick || !told.said && told.open && !told.scene.isLoaded)
                {
                    scenesTold.RemoveAt(i--);
                    continue;
                }
                sent++;
                if (told.said && !again) continue;
                told.said = true;
                told.build = build;
                told.tick = statusNow.verifiedTick;
                scenesTold[i] = told;
                SendScene(told.open ? "UnityEngine.OpenScene" : "UnityEngine.CloseScene", told.asset, false);
            }
        }

        /// <summary>
        /// Call this from an <c>IPurrNetworkScenes</c> network when it has loaded <paramref name="scene"/> on this
        /// machine.
        /// </summary>
        public void SceneCame(UnityEngine.SceneManagement.Scene scene)
        {
            if (!scene.IsValid() || !scene.isLoaded || embed == IntPtr.Zero) return;
            foreach (var load in sceneLoads)
            {
                if (load.path == scene.path) return; // The match asked: shown as Unity says it loaded (SceneLoaded)
            }
            var claimed = false;
            foreach (var had in sceneOf.Values) claimed |= had == scene;
            if (!claimed) scenesStarted.Add(scene);
            var asset = map != null ? AssetOfScene(scene.path) : -1;
            if (asset < 0) return;
            TakeOut(asset); // One that went before the match had it is here again
            foreach (var told in scenesTold)
            {
                if (told.open && told.asset == asset && told.scene == scene) return;
            }
            scenesTold.Add(new SceneTold { asset = asset, open = true, scene = scene });
        }

        bool Loading(SceneRoot root)
        {
            foreach (var load in sceneLoads)
            {
                if (load.root == root) return true;
            }
            return false;
        }

        // A loaded instance of the scene at `path`, open as this started, that no root has, or none.
        UnityEngine.SceneManagement.Scene Unclaimed(string path)
        {
            foreach (var scene in scenesStarted)
            {
                if (!scene.IsValid() || !scene.isLoaded || scene.path != path || sceneUnloads.Contains(scene)) continue;
                // A restart can replace a root with another of the same path while verification lags.
                // Only HeldRestore may return the old copy, and only to its original root.
                if (scenesHeld.Contains(scene)) continue;
                var claimed = false;
                foreach (var had in sceneOf.Values) claimed |= had == scene;
                if (!claimed) return scene;
            }
            return default;
        }

        void Unload(UnityEngine.SceneManagement.Scene scene)
        {
            scenesStarted.Remove(scene);
            if (!scene.IsValid() || !scene.isLoaded) return;
            OutsideGo(scene);
            // A network that loads scenes unloads its own: here, or from the server. One it keeps (the scene its
            // manager is in) is there for the next root of that scene.
            if (networkNow is IPurrNetworkScenes loads && loads.Unload(this, scene, out var began))
            {
                if (began) sceneUnloads.Add(scene);
                else scenesStarted.Add(scene);
                return;
            }
            // Unity unloads no scene that is the only one loaded, and one on its way in or out is not: it goes once
            // another is loaded (LetKeptGo)
            var staying = 0;
            for (var i = 0; i < UnityEngine.SceneManagement.SceneManager.sceneCount; i++)
            {
                var other = UnityEngine.SceneManagement.SceneManager.GetSceneAt(i);
                if (other.isLoaded && !sceneUnloads.Contains(other)) staying++;
            }
            // ...nor does one the match's first scene takes the place of, till that one wakes (TakePlace)
            var forFirst = networkNow is not IPurrNetworkScenes && FirstLoads();
            if (staying <= 1 || forFirst)
            {
                keptForFirst |= forFirst;
                if (!scenesKept.Contains(scene)) scenesKept.Add(scene);
                return;
            }
            sceneUnloads.Add(scene);
            UnityEngine.SceneManagement.SceneManager.UnloadSceneAsync(scene);
        }

        // Scenes whose roots went while each was the only scene loaded, so that it stayed: one the match closed, or
        // one a match that ended left and the next didn't take (scenesLeft). Left for good, it showed nothing from
        // there on and was there twice beside the next match's instance. They are no root's again, and go as the next
        // scene is loaded, whoever loaded it. So do those the match's first scene takes the place of.
        readonly List<UnityEngine.SceneManagement.Scene> scenesKept = new List<UnityEngine.SceneManagement.Scene>();

        void LetKeptGo(UnityEngine.SceneManagement.Scene loaded)
        {
            // Not for another beside them: one loaded by hand, or for a root that went while it loaded
            if (keptForFirst && FirstLoads() && !sceneLoads.Exists(load => load.path == loaded.path && Wanted(load.root))) return;
            keptForFirst = false;
            for (var i = scenesKept.Count - 1; i >= 0; i--)
            {
                var kept = scenesKept[i];
                scenesKept.RemoveAt(i);
                if (!kept.IsValid() || !kept.isLoaded) continue; // Another unloaded it meanwhile: a scene loaded alone, say
                // What this shows of the match as it is now went into the active scene as it woke (Place), which was
                // the kept one while it was alone: it goes on in the scene that came. Of one whose own objects are gone
                // (ClearOld), so does all there is: what the new scene's scripts made as they woke, too
                if (scenesCleared.Remove(kept))
                {
                    foreach (var top in kept.GetRootGameObjects()) UnityEngine.SceneManagement.SceneManager.MoveGameObjectToScene(top, loaded);
                }
                else
                {
                    MoveShown(shown, kept, loaded);
                    MoveShown(shownLocal, kept, loaded);
                }
                // The active scene, as one loaded alone is: its lighting, and where what wakes next is put
                if (kept == UnityEngine.SceneManagement.SceneManager.GetActiveScene()) UnityEngine.SceneManagement.SceneManager.SetActiveScene(loaded);
                sceneUnloads.Add(kept);
                UnityEngine.SceneManagement.SceneManager.UnloadSceneAsync(kept);
            }
        }

        static void MoveShown(Dictionary<PurrEntityId, PurrEntity> byId, UnityEngine.SceneManagement.Scene from, UnityEngine.SceneManagement.Scene to)
        {
            foreach (var view in byId.Values)
            {
                if (OnItsOwn(view) && view.gameObject.scene == from)
                {
                    UnityEngine.SceneManagement.SceneManager.MoveGameObjectToScene(view.gameObject, to);
                }
            }
        }

        // The instance of its scene that shows the scene's entity `row` of `asset`: its root's, the entity up its
        // parents that's its scene's node 0; else the first instance of it its world has. Never a scene loaded by hand.
        UnityEngine.SceneManagement.Scene SceneOf(int row, int asset)
        {
            for (var at = row; (uint)at < (uint)packet.EntityCount;)
            {
                if (SourceOf(at, out var upAsset, out var upNode) && upAsset == asset && upNode == 0)
                {
                    return sceneOf.TryGetValue(new SceneRoot(packet.Entity(at)), out var scene) ? scene : default;
                }
                var entity = packet.Entity(at);
                if (!entity.hasParent) break;
                at = (int)entity.parent;
            }
            var path = map.Of(asset).path;
            var local = (uint)row < (uint)packet.EntityCount && packet.Entity(row).local;
            foreach (var pair in sceneOf)
            {
                if (pair.Key.local == local && pair.Value.path == path) return pair.Value;
            }
            // Scene.Keep detached this object before we joined. The original source scene can still supply
            // its GameObject this frame. Never borrow a copy while the match's own root is loading.
            if (!local && scenesLeft.Count > 0 && !sceneRoots.ContainsValue(asset))
                return JoinedSource(path, scenesLeft, scenesGoing);
            return default;
        }

        internal static UnityEngine.SceneManagement.Scene JoinedSource(string path,
            List<(UnityEngine.SceneManagement.Scene scene, bool local)> left, List<UnityEngine.SceneManagement.Scene> going)
        {
            foreach (var (scene, local) in left)
                if (!local && going.Contains(scene) && scene.path == path) return scene;
            return default;
        }

        // A scene loaded: one of this runner's for a root, which it shows (or unloads, if its root's gone meanwhile).
        // Any other is local, and left alone.
        void SceneLoaded(UnityEngine.SceneManagement.Scene scene, UnityEngine.SceneManagement.LoadSceneMode mode)
        {
            if (scenesLeft.Count > 0) LeftGoAsAnotherComes(scene);
            if (scenesKept.Count > 0) LetKeptGo(scene);
            for (var i = 0; i < sceneLoads.Count; i++)
            {
                if (sceneLoads[i].path != scene.path) continue;
                var root = sceneLoads[i].root;
                var first = !root.local && FirstSceneComing();
                sceneLoads.RemoveAt(i);
                if (sceneRoots.ContainsKey(root) && !sceneOf.ContainsKey(root))
                {
                    // (A second's frames at most: an unload Unity never ends holds nothing up)
                    if (first) placeTaken = Time.frameCount + 60;
                    sceneOf[root] = scene;
                    scenesToSettle.Add(scene);
                    if (movesScenes) settled = false; // What the match moved there meanwhile is placed in it (AtTop)
                }
                else
                {
                    if (keptForFirst) Clear(scene); // The old level is up still, and the one that comes meets nothing of this
                    Unload(scene);
                }
                return;
            }
            handLoaded.Add(scene); // For the next frame, which knows whether this machine is in a match then
        }

        // A scene unloaded: one this runner unloaded, or one of the match's another unloaded, which is loaded again.
        void SceneUnloaded(UnityEngine.SceneManagement.Scene scene)
        {
            scenesStarted.Remove(scene);
            homesOf.Remove(scene);
            OutsideGo(scene);
            showedIn.Remove(scene);
            scenesLeft.RemoveAll(left => left.scene == scene); // Another unloaded it: a scene loaded alone, say
            scenesHeld.Forget(scene);
            if (sceneUnloads.Remove(scene)) return;
            var had = false;
            foreach (var pair in sceneOf)
            {
                if (pair.Value != scene) continue;
                had = true;
                // The network's doing, on the machine that runs the match: the match has the scene no more
                if (!pair.Key.local && networkNow is IPurrNetworkScenes loads && loads.Unloaded(this, scene))
                {
                    scenesClosing.Add(pair.Key);
                    scenesTold.Add(new SceneTold { asset = sceneRoots.TryGetValue(pair.Key, out var asset) ? asset : AssetOfScene(scene.path), scene = scene });
                }
                sceneOf.Remove(pair.Key);
                break;
            }
            // ...and of one no root has yet, while a match is on or the game's first is on its way. (Between matches it
            // says nothing of the next, which may start in that scene by name)
            if (!had && (state == PurrSessionState.Connected || !matchHad) && networkNow is IPurrNetworkScenes its && its.Unloaded(this, scene))
            {
                var asset = AssetOfScene(scene.path);
                if (asset >= 0) scenesOut.Add((asset, 0));
            }
        }

        int AssetOfScene(string path) => AssetOfScene(map, path);

        static int AssetOfScene(PurrUnityMap map, string path)
        {
            for (var k = 0; map != null && k < map.assets.Length; k++)
            {
                if (map.assets[k].scene && map.assets[k].path == path) return k;
            }
            return -1;
        }

        AsyncOperation LoadScene(string path)
        {
            if (string.IsNullOrEmpty(path)) return null; // The editor's untitled scene, which has no file to load again
            var additive = new UnityEngine.SceneManagement.LoadSceneParameters(UnityEngine.SceneManagement.LoadSceneMode.Additive);
#if UNITY_EDITOR
            // In Play mode, any scene of the project, in Build Settings or not
            return UnityEditor.SceneManagement.EditorSceneManager.LoadSceneAsyncInPlayMode(path, additive);
#else
            var loading = UnityEngine.SceneManagement.SceneManager.LoadSceneAsync(path, additive);
            // Asked again each frame the match has the scene: said once a scene a match
            if (loading == null && scenesMissing.Add(path)) Debug.LogError($"Purr: the match loaded {path}, which isn't in this build. Add it to File > Build Profiles > Scene List.");
            return loading;
#endif
        }

        // Every match this machine starts of its own starts with the scenes open as the runner first began (as Play
        // began, for Play's; the level a menu loaded, where that made the runner), or the ones loaded by hand since
        // while in no match (NextStartsWith), of those holding Purr entities, rather than Build Settings' first: the
        // first match, the
        // game's Session.Start() (in simulated code or plain C#), and one started again for a build that can't be
        // carried over. Each start of Main is held for it (PurrEmbedDesc.startHeld; PurrEmbedStatus.startHeld says one
        // is) and opens with UnityEngine.OpenScene for each scene, the first with `only` (purr_embed_opening), whose
        // handler runs before Main's EarlySpawned handlers, so UnityEngine.Begin finds them opened and loads nothing.
        // Every machine has the match so: one that joins gets the host's world, or its start, opening and all. A match
        // joined, and one started in a scene named (Session.Start(Arena)), aren't held and take none, but for one joined
        // with a pass, which the first player there opens.
        //
        // None where the one scene of them open is Build Settings' first: the match starts with that scene by itself
        // (UnityEngine.Begin), so the editor's match is the one a player of this project plays, tick for tick and
        // hash for hash (unity/tests/players.mjs compares the two).
        List<string> startScenes; // By path: null till the runner first began
        readonly List<int> openingScenes = new List<int>(); // ...by a build's numbers
        bool holdsStarts; // This runner's embed holds its starts for them

        // The scenes the match's starts open with, read as the runner first begins: a game it begins again (its
        // network's next) starts with them too, not with what the last match had loaded, unless none of them is open any
        // more: the network or a menu loaded others. Whether starts are held for them: always in Play, as which scenes they
        // are can change while the game runs, and one held and given none starts as it would have.
        bool ReadStartScenes()
        {
            if (!Application.isPlaying) return false;
            if (startScenes != null && networkNow is IPurrNetworkStart && !startScenes.Exists(scenesOpen.Contains)) startScenes = null;
            startScenes ??= new List<string>(scenesOpen);
            return true;
        }

        // The start's scenes by `map`'s numbers, into openingScenes: false for none to open with
        bool OpeningScenes(PurrUnityMap map) => OpeningScenes(map, startScenes, StartScenePath(), openingScenes);

        // Node zero is the bake's container. A Build Settings scene with just that node
        // is loadable by the match, but opening it in plain Unity code doesn't enlist it.
        static bool HasSceneObjects(PurrUnityMap map, int asset) => map.Of(asset)?.nodes is { Length: > 1 };

        internal static bool OpeningScenes(PurrUnityMap map, List<string> startScenes, string first, List<int> openingScenes)
        {
            openingScenes.Clear();
            if (startScenes == null || startScenes.Count == 0 || map == null) return false;
            // The first scene open alone, as a player build starts: nothing to read for it
            if (startScenes.Count == 1 && startScenes[0] == first) return false;
            foreach (var path in startScenes)
            {
                var asset = AssetOfScene(map, path);
                if (HasSceneObjects(map, asset) && !openingScenes.Contains(asset)) openingScenes.Add(asset);
            }
            if (openingScenes.Count == 1 && openingScenes[0] == AssetOfScene(map, first)) openingScenes.Clear();
            return openingScenes.Count > 0;
        }

        // The scenes of the match running, by its build's numbers: what the match of a Consensus room opened from it
        // starts with. The active one first, which the others come beside.
        bool MatchScenes()
        {
            openingScenes.Clear();
            if (map == null) return false;
            var active = AssetOfScene(UnityEngine.SceneManagement.SceneManager.GetActiveScene().path);
            foreach (var pair in sceneRoots)
            {
                if (pair.Key.local || openingScenes.Contains(pair.Value)) continue;
                if (pair.Value == active) openingScenes.Insert(0, pair.Value);
                else openingScenes.Add(pair.Value);
            }
            if (openingScenes.Count == 1 && openingScenes[0] == AssetOfScene(map, StartScenePath())) openingScenes.Clear();
            return openingScenes.Count > 0;
        }

        // A start held for them (PurrEmbedStatus.startHeld) takes the scenes, by the running build's numbers: then the
        // next frame, or request, starts it. One of a room this machine's match is opened in, or left for, takes that
        // match's
        void OpenWithStartScenes()
        {
            if (!holdsStarts || embed == IntPtr.Zero || schema == null) return;
            PurrEmbedStatus now;
            library.Status(embed, &now);
            if (now.startHeld == 0 || !(now.startHeld == 2 && !menuWaits ? MatchScenes() : OpeningScenes(map))) return;
            var type = schema.TypeIndex("UnityEngine.OpenScene");
            var t = type >= 0 ? schema.Type(type) : null;
            var assetField = t?.Field("asset");
            var onlyField = t?.Field("only");
            for (var i = 0; assetField != null && onlyField != null && i < openingScenes.Count; i++)
            {
                var value = new byte[Math.Max(1, (int)t.size)];
                BitConverter.GetBytes(openingScenes[i]).CopyTo(value, (int)assetField.offset);
                value[onlyField.offset] = (byte)(i == 0 ? 1 : 0); // The first: these, and no others
                fixed (byte* bytes = value)
                {
                    if (library.Opening(embed, (uint)type, bytes, (uint)value.Length) == 0) break; // Not held: none
                }
            }
            openingScenes.Clear();
        }

        // The scene the match starts with by itself: the first Build Settings has on, as purr reads it for
        // UnityEngine.Begin (first_build_scene in compiler/cli/unity_assets.c). Null for none. The project's list, which
        // purr reads: an active Build Profile's own may be another (PurrPlayerBuild.ProfileScenes).
        internal static string StartScenePath()
        {
#if UNITY_EDITOR
#if UNITY_6000_0_OR_NEWER
            var scenes = UnityEditor.EditorBuildSettings.globalScenes;
#else
            var scenes = UnityEditor.EditorBuildSettings.scenes;
#endif
            foreach (var scene in scenes)
            {
                if (scene.enabled) return scene.path;
            }
            return null;
#else
            return UnityEngine.SceneManagement.SceneManager.sceneCountInBuildSettings > 0
                ? UnityEngine.SceneManagement.SceneUtility.GetScenePathByBuildIndex(0) : null;
#endif
        }

        // UnityEngine.OpenScene, or CloseScene, for the scene `asset` (none for -1, or where this machine doesn't run
        // the match): the machine's own to say, whether or not a player of its plays.
        void SendScene(string command, int asset, bool only)
        {
            if (asset < 0 || embed == IntPtr.Zero || statusNow.server == 0 || state != PurrSessionState.Connected) return;
            var type = schema.TypeIndex(command);
            var t = schema.Type(type);
            var assetField = t?.Field("asset");
            var onlyField = t?.Field("only"); // (CloseScene has none)
            if (assetField == null) return;
            var value = new byte[Math.Max(1, (int)t.size)];
            BitConverter.GetBytes(asset).CopyTo(value, (int)assetField.offset);
            if (onlyField != null) value[onlyField.offset] = (byte)(only ? 1 : 0);
            fixed (byte* bytes = value) Taken(library.HostCommand(embed, (uint)type, bytes, (uint)value.Length), command);
        }

        static T Ensure<T>(GameObject on) where T : Component
        {
            return on.TryGetComponent<T>(out var had) ? had : on.AddComponent<T>();
        }

        static float Divide(float a, float b)
        {
            return b != 0f ? a / b : a;
        }

        // The row of the packet's entity `entity` in type `type`'s section this frame, or -1. Asking reads the type
        // from the match from then on.
        public int RowOf(int type, int entity)
        {
            Ask(type);
            return Row(type, entity);
        }

        // ...and a singleton's value this frame, null for one the packet hasn't
        internal byte* SingletonOf(int type)
        {
            return Ask(type) && packet.InMatch ? packet.Singleton((uint)type, out _) : null;
        }

        // FindAll<T>() in plain C# (PurrFound): type `type`'s rows in the packet in hand, which asking reads from the
        // match from here on; 0 for none
        internal int FoundRows(int type, bool local, out uint stride, out uint* entities, out byte* values)
        {
            stride = 0;
            entities = null;
            values = null;
            if (borrowed != 0 && !asked[ownerOf[type]] && !InPacket(ownerOf[type]))
                throw new InvalidOperationException($"Call FindAll for {schema.types[type].name} before Read or CopyTo. Adding a new type while reading could move the frame's rows.");
            if (!Ask(type)) return 0;
            return packet.Rows((uint)type, out stride, out entities, out values, local);
        }

        internal int Frames => frames; // Moves once a frame, as the frame's packet is read

        int Row(int type, int entity)
        {
            if ((uint)entity >= (uint)packet.EntityCount) return -1;
            var table = RowsOf(type);
            return table != null ? table[entity] : -1;
        }

        // Each of the packet's entities' row in type `type`'s section this frame, -1 for an entity without it: made
        // the first time a frame asks for the type, and null for a type the schema hasn't.
        int[] RowsOf(int type)
        {
            if (schema == null || (uint)type >= (uint)schema.types.Length) return null;
            var count = packet.EntityCount;
            if (rows.Length < schema.types.Length)
            {
                Array.Resize(ref rows, schema.types.Length);
                Array.Resize(ref rowsAt, schema.types.Length);
                Array.Resize(ref rowsStamp, schema.types.Length);
                Array.Resize(ref rowsCount, schema.types.Length);
                Array.Resize(ref rowsLocal, schema.types.Length);
                for (var i = 0; i < rowsLocal.Length; i++) rowsLocal[i] = schema.types[i].kind == "local";
            }
            var table = rows[type];
            // Room to grow into, so entities coming one at a time don't make a table each
            if (table == null || table.Length < count)
            {
                table = rows[type] = new int[Math.Max(Math.Max(count, 16), (table?.Length ?? 0) * 2)];
                rowsStamp[type] = 0;
            }
            if (rowsAt[type] != packetSerial)
            {
                rowsAt[type] = packetSerial;
                // The rows the table was made of, by the packet's word: it says where each entity's is still
                var stamp = rowsLocal[type] ? 0 : packet.Stamp((uint)type);
                if (stamp != 0 && stamp == rowsStamp[type] && count == rowsCount[type]) return table;
                rowsStamp[type] = stamp;
                rowsCount[type] = count;
                for (var i = 0; i < count; i++) table[i] = -1;
                var n = packet.Rows((uint)type, out _, out var entities, out _, rowsLocal[type]);
                for (var k = 0; k < n; k++)
                {
                    var e = entities[k];
                    if (e < (uint)count) table[e] = k;
                }
            }
            return table;
        }

        // `T`'s component of the packet's entity `entity`: dev.purrnet.cheetah.generated's data struct (PurrNet.Cheetah.Game.Ball), a struct the
        // game's C# declares, or a Value (PurrTypeAttribute names its type).
        // `value` is what was read before (or zero), whose lists, maps, sets, grids and text are filled where they are,
        // and is left as it was without one. A data struct's local fields ([Local]) are read from its local part's row.
        internal bool Find<T>(int entity, ref T value)
        {
            ref var at = ref RowsRead<T>.At;
            if (!Stands(at) && !Take(ref at, PurrValue<T>.Index(schema), PurrValue<T>.Local)) return false;
            var row = at.Row(entity);
            if (row < 0) return false;
            var bytes = at.values + (long)row * at.stride;
            var size = schema.types[at.type].size;
            if (at.stride == size && PurrValue<T>.Direct(size))
            {
                value = global::Unity.Collections.LowLevel.Unsafe.UnsafeUtility.As<byte, T>(ref *bytes);
                return true;
            }
            value = PurrValue<T>.Read(schema, bytes, size, packet, this, value);
            var local = PurrValue<T>.LocalIndex(schema);
            if (local < 0) return true;
            // Its local fields from its local part's row; none where it has none
            var localRow = Row(local, entity);
            value = PurrValue<T>.ReadLocal(localRow >= 0 ? packet.Row((uint)local, localRow, out _, true) : null, schema.types[local].size, packet, this, value);
            return true;
        }

        // Whether the packet's entity `entity` has `T`'s component, its value unread
        internal bool Has<T>(int entity)
        {
            ref var at = ref RowsRead<T>.At;
            return (Stands(at) || Take(ref at, PurrValue<T>.Index(schema), PurrValue<T>.Local)) && at.Row(entity) >= 0;
        }

        // One type's rows of the packet in hand, for scripts that read one entity's after another's: which row is an
        // entity's, and where the values are. Taken again for another packet, one written again included, and where
        // local state was written since, which a read has to see.
        internal struct TypeRows
        {
            public PurrRunner of;
            public PurrSchema schema;
            public int serial, type, count;
            public int[] rows;
            public byte* values;
            public uint stride;

            public int Row(int entity) => (uint)entity < (uint)count ? rows[entity] : -1;
        }

        static class RowsRead<T>
        {
            internal static TypeRows At;
        }

        bool Stands(in TypeRows at)
        {
            return at.serial == packetSerial && !written && ReferenceEquals(at.of, this) && ReferenceEquals(at.schema, schema) && embed != IntPtr.Zero;
        }

        // The schema's type `type` asked for (Ask) and its rows found: false, `at` standing for nothing, where the
        // packet doesn't carry it
        bool Take(ref TypeRows at, int type, bool local)
        {
            at.of = null;
            if (type < 0 || !Ask(type)) return false;
            var table = RowsOf(type);
            if (table == null) return false;
            packet.Rows((uint)type, out at.stride, out _, out at.values, local);
            at.type = type;
            at.rows = table;
            at.count = packet.EntityCount;
            at.serial = packetSerial;
            at.schema = schema;
            at.of = this;
            return true;
        }

        // ---------------------------------------------------------------------------------------------------------------
        // Scripts writing local state (purr_embed_local_value): a data struct's local fields, or a local singleton whole,
        // as local code writes them. The match changes through commands alone, so a value one of whose match fields
        // isn't what the match has is refused whole, and said in the Console. Purr's views see what's written in the
        // next frame (this frame's ran before scripts' Update, the runner's being first), and what reads it here from
        // then on has it (the packet is written again for the next read).

        PurrLocalWriter localWriter;
        bool written; // A write since the packet in hand: the next read writes it again
        readonly Dictionary<Type, object> now = new Dictionary<Type, object>(); // Of PurrKept<T>: the match's values a write is told apart from

        // What refused Sets said this Play session, each once: by type and field for a match
        // field given another value, by type and reason for the rest. A script repeating one every frame says it once;
        // every refused call still returns false. Started over as a game starts (OnEnable) and as Play does.
        static readonly HashSet<(Type, string)> refused = new HashSet<(Type, string)>();

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void RefusedStartOver() => refused.Clear();

        // Whether a refusal of `type` for `reason` is this Play session's first, which the Console is told
        internal static bool FirstRefusal(Type type, string reason) => refused.Add((type, reason));

        // The reasons a Set is refused, which key what's said once
        internal const string NoGame = "no game", NoType = "no type", NoLocalSingleton = "no local singleton", NoSingleton = "no singleton",
                              NothingLocalToWrite = "nothing local", NotWritable = "not writable", NoMatch = "no match",
                              LocalComponent = "local component", NoComponent = "no component", NotThisFrame = "not this frame",
                              NoEntity = "no entity", NoInput = "no input";

        // The singleton `T` written: a local singleton of the game's whole (in a match or not), or a match singleton's
        // local fields ([Local]). False, saying why in the Console the first time, where nothing was written: no game
        // running, a type that's no singleton of the running build's, one with nothing local, no match for a match
        // singleton's, or a match field given another value than the match has.
        /// <summary>
        /// Writes singleton <typeparamref name="T"/>: a local one whole, or the <c>[Local]</c> fields of one of the
        /// match's. False if nothing was written, and the Console says why.
        /// </summary>
        public bool Set<T>(T value)
        {
            if (!Writing<T>(out var type, this)) return false;
            var laid = schema.types[type];
            if (PurrValue<T>.WhollyLocal)
            {
                if (laid.kind != "struct" || Array.IndexOf(schema.singletons, type) >= 0)
                {
                    if (FirstRefusal(typeof(T), NoLocalSingleton))
                    {
                        Debug.LogError($"Purr: {PurrValue<T>.PurrName} isn't a local singleton in the running build, so Set<{typeof(T).Name}> wrote nothing.", this);
                    }
                    return false;
                }
                if (!Writable<T>(true)) return false;
                // What the local state has now, in a match or not, so what C# has no type for stays as it is
                Ask(type);
                var current = packet.Singleton((uint)type, out var stride);
                return WriteLocal(type, type, default, value, current != null && stride == laid.size ? current : null, true);
            }
            if (laid.kind != "singleton")
            {
                if (FirstRefusal(typeof(T), NoSingleton))
                {
                    Debug.LogError($"Purr: {PurrValue<T>.PurrName} isn't a singleton in the running build (it's a {laid.kind}). Set an entity's component with entity.Set<{typeof(T).Name}>(...) on its PurrEntity.", this);
                }
                return false;
            }
            var local = PurrValue<T>.LocalIndex(schema);
            if (local < 0) return NothingLocal<T>(this);
            if (!Writable<T>(false)) return false;
            uint valuesStride = 0;
            var values = Ask(type) && packet.InMatch ? packet.Singleton((uint)type, out valuesStride) : null;
            if (values == null)
            {
                if (FirstRefusal(typeof(T), NoMatch))
                {
                    Debug.LogWarning($"Purr: Set<{typeof(T).Name}> was called with no match running, so it wrote nothing.", this);
                }
                return false;
            }
            // Read into a value of its own, so what `value` holds (a list it read before, say) stays as it is
            var kept = Now<T>();
            kept.Value = ReadSingletonValue(type, values, valuesStride, kept.Value);
            if (MatchChanged(value, kept.Value, this)) return false;
            var bytes = packet.Singleton((uint)local, out var localStride, true);
            return WriteLocal(type, local, default, value, bytes != null && localStride == schema.types[local].size ? bytes : null, false);
        }

        PurrKept<T> Now<T>()
        {
            if (!now.TryGetValue(typeof(T), out var held)) now[typeof(T)] = held = new PurrKept<T>();
            return (PurrKept<T>)held;
        }

        bool Writable<T>(bool whole)
        {
            if (PurrValue<T>.Writes(whole)) return true;
            if (FirstRefusal(typeof(T), NotWritable))
            {
                Debug.LogError($"Purr: {typeof(T).Name} can't be set from a script. Use a struct from dev.purrnet.cheetah.generated (PurrNet.Cheetah.Game.X), or one your simulated code declares.", this);
            }
            return false;
        }

        // ...and an entity's component `T` (PurrEntity.Set): its local fields, the entity's; a local entity's whole
        internal bool SetComponent<T>(PurrEntity view, int entity, PurrEntityId id, in T value)
        {
            if (!Writing<T>(out var type, view)) return false;
            var laid = schema.types[type];
            if (PurrValue<T>.WhollyLocal || laid.kind != "component")
            {
                if (FirstRefusal(typeof(T), PurrValue<T>.WhollyLocal ? LocalComponent : NoComponent))
                {
                    Debug.LogError(PurrValue<T>.WhollyLocal
                        ? $"Purr: {PurrValue<T>.PurrName} is a [Local] singleton, not a component, so Set<{typeof(T).Name}> on an entity wrote nothing. Use runner.Set."
                        : $"Purr: {PurrValue<T>.PurrName} isn't a component in the running build (it's a {laid.kind}), so Set<{typeof(T).Name}> wrote nothing.", view);
                }
                return false;
            }
            if (view.local)
            {
                // This machine's alone, all of it local: written whole, from what the local entity has now, as local code
                // sets one
                if (!Writable<T>(true)) return false;
                if (!Ask(type) || Row(type, entity) < 0)
                {
                    if (FirstRefusal(typeof(T), NotThisFrame))
                    {
                        Debug.LogError($"Purr: {view.name}'s local entity has no {PurrValue<T>.PurrName} this frame, so Set<{typeof(T).Name}> wrote nothing.", view);
                    }
                    return false;
                }
                var row = Row(type, entity);
                var current = row >= 0 ? packet.Row((uint)type, row, out _) : null;
                return WriteLocal(type, type, id, value, current, true);
            }
            var local = PurrValue<T>.LocalIndex(schema);
            if (local < 0) return NothingLocal<T>(view);
            if (!Writable<T>(false)) return false;
            if (!Ask(type) || Row(type, entity) < 0)
            {
                if (FirstRefusal(typeof(T), NotThisFrame))
                {
                    Debug.LogError($"Purr: {view.name}'s entity has no {PurrValue<T>.PurrName} this frame, so Set<{typeof(T).Name}> wrote nothing.", view);
                }
                return false;
            }
            // Read into a value of its own, so what `value` holds (a list it read before, say) stays as it is
            var kept = Now<T>();
            Find(entity, ref kept.Value);
            if (MatchChanged(value, kept.Value, view)) return false;
            var localRow = Row(local, entity);
            var bytes = localRow >= 0 ? packet.Row((uint)local, localRow, out _, true) : null;
            return WriteLocal(type, local, id, value, bytes, false);
        }

        // Whether `T` can be written now, with its schema type
        bool Writing<T>(out int type, UnityEngine.Object context)
        {
            type = -1;
            if (embed == IntPtr.Zero || schema == null)
            {
                if (FirstRefusal(typeof(T), NoGame)) Debug.LogWarning($"Purr: Set<{typeof(T).Name}> was called with no game running, so it wrote nothing.", context);
                return false;
            }
            type = PurrValue<T>.Index(schema);
            if (type < 0)
            {
                if (FirstRefusal(typeof(T), NoType)) Debug.LogError($"Purr: {typeof(T).Name} isn't in the running build, so Set wrote nothing. Build the game again.", context);
                return false;
            }
            return true;
        }

        static bool NothingLocal<T>(UnityEngine.Object context)
        {
            if (FirstRefusal(typeof(T), NothingLocalToWrite))
            {
                Debug.LogError($"Purr: {PurrValue<T>.PurrName} has no [Local] fields, so Set<{typeof(T).Name}> can't write it. Change it with a [Command] method.", context);
            }
            return false;
        }

        // Whether one of `value`'s match fields isn't what the match has (`had`, read this frame), which refuses the
        // whole write: said once a field
        static bool MatchChanged<T>(in T value, in T had, UnityEngine.Object context)
        {
            var changed = PurrValue<T>.Changed(value, had);
            if (changed == null) return false;
            if (FirstRefusal(typeof(T), changed))
            {
                var name = PurrValue<T>.PurrName;
                Debug.LogError($"Purr: {name}.{changed} belongs to the match, so Set<{typeof(T).Name}> wrote nothing. Change {changed} with a [Command] method, and change only [Local] fields with Set.", context);
            }
            return true;
        }

        // `value` written into the local fields `local` (the schema's type), whose bytes now are `current` (null for
        // none), of the entity `id` (none for a singleton): all of it where `whole`, else its local fields
        bool WriteLocal<T>(int type, int local, PurrEntityId id, in T value, byte* current, bool whole)
        {
            localWriter ??= new PurrLocalWriter(this);
            var laid = schema.types[local];
            var into = localWriter.Begin(current, (int)laid.size, schema, laid);
            PurrValue<T>.Write(value, into, laid.size, localWriter, whole);
            var bytes = localWriter.Bytes(out var size);
            var ok = library.LocalValue(embed, (uint)local, id.birth, id.lineage, bytes, size) != 0;
            if (!ok) NotTaken(typeof(T), PurrValue<T>.PurrName, this);
            for (var i = 0; ok && i < localWriter.ObjectCount; i++) GiveObject(local, localWriter.ObjectOffsets[i], id, localWriter.Objects[i]);
            written |= ok;
            return ok;
        }

        // ---------------------------------------------------------------------------------------------------------------
        // What PurrIdentities asks for the game's simulated classes (CSharp/PurrIdentities.cs): a [Local] field plain C#
        // wrote, written into its entity's local fields as a script's Set is, with the fields nothing wrote left as
        // the game has them; and an entity by its handle, shown through a GameObject or not.

        // The packet in hand written again where a script wrote local state since it was, once before a run of writes
        // that each start from what it has: what one of them leaves alone is then what the game has now. Not while a
        // reader holds the packet's bytes (Reading): the next ask after it writes it again.
        internal void LocalFresh()
        {
            if (!written || Held) return;
            written = false;
            Reread();
        }

        // Whether the packet's entity `entity` has the component `type` in the packet in hand, which carries the type
        // (InPacket): nothing is asked of the match, and nothing read again
        internal bool HasRow(int type, int entity)
        {
            return Row(type, entity) >= 0;
        }

        // ...and which of the type's rows it is, -1 for none
        internal int RowIn(int type, int entity)
        {
            return Row(type, entity);
        }

        // A write of the local fields `local` (the schema's type of a component's local part) of the packet's entity
        // `entity`: their bytes as the packet in hand has them (zeros for an entity with none there), each text and
        // container left as it is until something is written there. Null for no such type of the running game.
        internal byte* LocalBegin(int local, int entity)
        {
            if (schema == null || (uint)local >= (uint)schema.types.Length) return null;
            var laid = schema.types[local];
            if (laid.kind != "local") return null;
            var row = Row(local, entity);
            var current = row >= 0 ? packet.Row((uint)local, row, out _, true) : null;
            localWriter ??= new PurrLocalWriter(this);
            return localWriter.Begin(current, (int)laid.size, schema, laid);
        }

        // A text of the write begun: what its field holds
        internal uint LocalHold(string text)
        {
            return localWriter != null ? localWriter.Text(text).handle : 0;
        }

        // ...and `size` bytes of a list of the write begun, zeros, at `at` until the next: what its field holds
        internal uint LocalReserve(int size, out byte* at)
        {
            var handle = localWriter.Reserve(size, out var place);
            at = localWriter.HeldAt(place);
            return handle;
        }

        // Gives the write begun to the game, for the entity of that handle. False where it took none of it.
        internal bool LocalSend(int local, ulong birth, ulong lineage)
        {
            if (localWriter == null || embed == IntPtr.Zero) return false;
            var bytes = localWriter.Bytes(out var size);
            var ok = library.LocalValue(embed, (uint)local, birth, lineage, bytes, size) != 0;
            written |= ok;
            return ok;
        }

        // A single-field write into a local state type (purr_embed_local_field): zeroed bytes for the field alone,
        // without reading or touching sibling fields.
        internal byte* LocalFieldBegin(int size)
        {
            localWriter ??= new PurrLocalWriter(this);
            return localWriter.BeginField(size);
        }

        internal bool LocalFieldSend(int local, int offset, ulong birth, ulong lineage, bool markWritten = true)
        {
            if (localWriter == null || embed == IntPtr.Zero) return false;
            var bytes = localWriter.Bytes(out var size);
            var ok = library.LocalField(embed, (uint)local, (uint)offset, birth, lineage, bytes, size) != 0;
            if (markWritten) written |= ok;
            return ok;
        }

        // Reads a single flat field or plain List<T> back from the last frame's local state without rebuilding the packet.
        internal byte* ReadLocalField(int local, int offset, ulong birth, ulong lineage, out uint size)
        {
            size = 0;
            if (embed == IntPtr.Zero) return null;
            uint n = 0;
            var bytes = library.ReadLocalField(embed, (uint)local, (uint)offset, birth, lineage, &n);
            size = n;
            return bytes;
        }

        // The GameObject showing the match entity of a handle this frame: null where none does
        internal PurrEntity ShownAs(ulong birth, ulong lineage)
        {
            return shown.TryGetValue(new PurrEntityId { birth = birth, lineage = lineage }, out var view) && !ReferenceEquals(view, null) && view.Row >= 0 ? view : null;
        }

        // Where the match entity of a handle is among the packet's entities this frame, -1 for one the frame hasn't:
        // its GameObject's place where one shows it, and else looked up among the packet's entities, which are gone
        // through once for a packet the first time one no GameObject shows is asked for
        internal int PlaceOf(ulong birth, ulong lineage)
        {
            var id = new PurrEntityId { birth = birth, lineage = lineage };
            if (shown.TryGetValue(id, out var view) && !ReferenceEquals(view, null) && view.Row >= 0) return view.Row;
            if (placesAt != packetSerial)
            {
                placesAt = packetSerial;
                places.Clear();
                var count = packet.EntityCount;
                for (var i = 0; i < count; i++)
                {
                    var row = packet.Entity(i);
                    if (!row.local) places[row.Key] = i;
                }
            }
            return places.TryGetValue(id, out var place) ? place : -1;
        }

        readonly Dictionary<PurrEntityId, int> places = new Dictionary<PurrEntityId, int>();
        int placesAt = -1;

        // ---------------------------------------------------------------------------------------------------------------
        // Local singletons' components (PurrSingletonComponent, PurrNet.Cheetah.Authoring.<Singleton>): set in a scene with no code,
        // written into the singleton as they come, read back in Play.

        readonly List<PurrSingletonComponent> sameSingleton = new List<PurrSingletonComponent>();

        // Those come since the last frame (the game's start, a scene loading, one enabled) are written, one a singleton:
        // the one in the active scene, else the first come, a warning naming the rest. One
        // edited in the Inspector is written again. Before the frame, so its views see them; the first frame's, from the
        // singleton's declared defaults where no packet has it yet.
        void ApplySingletonComponents()
        {
            if (!PurrSingletonComponent.Pending || embed == IntPtr.Zero || !live) return;
            PurrSingletonComponent.Pending = false;
            var present = PurrSingletonComponent.Present;
            for (var i = 0; i < present.Count; i++)
            {
                var c = present[i];
                if (c == null) continue;
                if (c.Applied && c.Edited)
                {
                    c.Edited = false;
                    WriteSingletonComponent(c);
                    continue;
                }
                if (c.Applied) continue;
                // Those of its singleton: which is written, of those present
                sameSingleton.Clear();
                foreach (var other in present)
                {
                    if (other != null && other.GetType() == c.GetType()) sameSingleton.Add(other);
                }
                PurrSingletonComponent chosen = null;
                var active = UnityEngine.SceneManagement.SceneManager.GetActiveScene();
                foreach (var other in sameSingleton)
                {
                    if (other.gameObject.scene == active && (chosen == null || other.Order < chosen.Order)) chosen = other;
                }
                var inActive = chosen != null;
                if (!inActive)
                {
                    foreach (var other in sameSingleton)
                    {
                        if (chosen == null || other.Order < chosen.Order) chosen = other;
                    }
                }
                var write = chosen != null && !chosen.Applied;
                if (write && !WriteSingletonComponent(chosen) && frames == 0)
                {
                    PurrSingletonComponent.Pending = true; // The game hadn't its local state yet: the next frame
                    continue;
                }
                foreach (var other in sameSingleton)
                {
                    other.Applied = true;
                    other.Chosen = other == chosen;
                }
                if (sameSingleton.Count > 1) WarnSameSingleton(chosen, inActive);
            }
        }

        void WarnSameSingleton(PurrSingletonComponent chosen, bool inActive)
        {
            var left = new StringBuilder();
            foreach (var other in sameSingleton)
            {
                if (other == chosen) continue;
                if (left.Length > 0) left.Append(", ");
                left.Append($"{other.name} in {SceneName(other)}");
            }
            Debug.LogWarning($"Purr: {sameSingleton.Count} components set the local singleton {chosen.PurrName}, but only {chosen.name} in " +
                             $"{SceneName(chosen)} is used ({(inActive ? "the active scene" : "the first loaded scene with one")}). Ignored: {left}. " +
                             "Keep one, or put the right one in the active scene.", chosen);
        }

        static string SceneName(Component c) => string.IsNullOrEmpty(c.gameObject.scene.name) ? "no scene" : c.gameObject.scene.name;

        // A local singleton's component's values written into the singleton, whole, as Set writes one: false, saying why the
        // first time, where nothing was
        bool WriteSingletonComponent(PurrSingletonComponent c)
        {
            var type = SingletonComponentType(c);
            var laid = schema.Type(type);
            if (laid == null)
            {
                if (FirstRefusal(c.GetType(), NoLocalSingleton))
                {
                    Debug.LogError($"Purr: {c.PurrName} on {c.name} doesn't match the running build's local singleton, so it wrote nothing. Build the game again.", c);
                }
                return false;
            }
            Ask(type);
            var current = packet.Singleton((uint)type, out var stride);
            // The first frame's: the singleton as the game starts it, its declared defaults
            var defaults = current == null || stride != laid.size ? laid.DefaultBytes() : null;
            if (stride != laid.size) current = null;
            localWriter ??= new PurrLocalWriter(this);
            fixed (byte* start = defaults)
            {
                var into = localWriter.Begin(current != null ? current : start, (int)laid.size, schema, laid);
                c.WriteValue(into, localWriter);
            }
            var bytes = localWriter.Bytes(out var size);
            var ok = library.LocalValue(embed, (uint)type, 0, 0, bytes, size) != 0;
            if (!ok)
            {
                if (frames > 0) NotTaken(c.GetType(), $"{c.name}'s {c.PurrName}", c);
                return false;
            }
            assets.Type = type;
            assets.Entity = default;
            assets.All = true;
            c.AssetsRun = assetsRun;
            c.WriteAssets(assets);
            written = true;
            return true;
        }

        // ...now, for its Write: what a script's change of its fields asks
        internal bool WriteSingletonComponentNow(PurrSingletonComponent c)
        {
            if (embed == IntPtr.Zero || schema == null) return false;
            Bind();
            return live && WriteSingletonComponent(c);
        }

        // The schema's type of a local singleton's component, or -1 for none of the running build's laid out as it is
        int SingletonComponentType(PurrSingletonComponent c)
        {
            if (c.TypeOf == schema) return c.Type;
            c.TypeOf = schema;
            var type = schema.TypeIndex(c.PurrName);
            var laid = schema.Type(type);
            c.Type = laid != null && laid.kind == "struct" && Array.IndexOf(schema.singletons, type) < 0 && laid.size == c.ValueSize ? type : -1;
            return c.Type;
        }

        // Each one present, its values this frame (Applied: the one written, or those left out, after its coming); the
        // one written hands Purr what changed of its Unity textures and objects, as an entity's components do
        void LiveSingletonComponents(bool read)
        {
            if (!read || !live) return;
            foreach (var c in PurrSingletonComponent.Present)
            {
                if (c == null || !c.Applied) continue;
                var type = SingletonComponentType(c);
                if (type < 0) continue;
                var values = packet.Singleton((uint)type, out var stride);
                if (values == null || stride != c.ValueSize) continue;
                Reading++; // A reader: the packet isn't written again under it
                try { c.ReadLive(values, packet, this); }
                finally { Reading--; }
                if (!c.Chosen) continue;
                assets.Type = type;
                assets.Entity = default;
                assets.All = c.AssetsRun != assetsRun;
                c.AssetsRun = assetsRun;
                c.WriteAssets(assets);
            }
        }

        /// <summary>Reads a singleton's value this frame. False outside a match.</summary>
        public bool TryGetSingleton<T>(out T value) where T : unmanaged
        {
            value = default;
            var type = TypeOf<T>.Index(schema);
            if (type < 0 || !Ask(type)) return false;
            var bytes = packet.Singleton((uint)type, out var stride, TypeOf<T>.Local);
            return TypeOf<T>.Read(bytes, stride, out value);
        }

        // ---------------------------------------------------------------------------------------------------------------
        // Time travel (purr/embed.h): a match this machine runs, recorded from its start, the worlds of its latest
        // ticks kept. Paused, it runs no tick, and the frames show the tick paused at or one shown again: its
        // entities, components and singletons in the packet, the GameObjects showing them and Purr's drawing. With
        // players of other machines in it, it never stops for them: it goes on behind the tick shown, and Resume shows
        // its latest again. Tick n is the world after n ticks.

        PurrTravel travelNow;

        /// <summary>Where time travel is, as of the last frame.</summary>
        public PurrTravel travel => travelNow;

        /// <summary>Whether matches are recorded here, as <see cref="timeTravel"/> says.</summary>
        public bool timeTravelOn => timeTravel == PurrTimeTravel.EditorAndPlayers || (timeTravel == PurrTimeTravel.Editor && Application.isEditor);

        /// <summary>
        /// Applies a changed <see cref="timeTravel"/> or <see cref="keepSeconds"/> to the running game.
        /// </summary>
        public void KeepTicks()
        {
            if (embed != IntPtr.Zero) library.TravelKeep(embed, timeTravelOn ? Mathf.Max(0.1f, keepSeconds) : 0f);
        }

        /// <summary>
        /// Pauses the match at its latest tick, or stops a recording from playing. False if it can't, and
        /// <c>travel.why</c> says why.
        /// </summary>
        public bool Pause() => TravelCall(() => library.Pause(embed, 1) != 0);

        /// <summary>Goes on from the match's latest tick, or plays a recording from the tick shown.</summary>
        public bool Resume() => TravelCall(() => library.Pause(embed, 0) != 0);

        /// <summary>Runs one tick while paused, or shows a recording's next tick.</summary>
        public bool Step() => TravelCall(() => library.Step(embed) != 0);

        /// <summary>
        /// Shows the match as it was after this many ticks, from <c>travel.first</c> to <c>travel.last</c>. Works while
        /// paused or in a recording.
        /// </summary>
        public bool ShowTick(uint tick) => TravelCall(() => library.Show(embed, tick) != 0);

        // Paused: the match goes back to the tick shown and on from there, the ticks after it gone, for the players of
        // other machines too. Which commands are in it stays as it was, so none comes twice.
        /// <summary>
        /// Goes back to the tick shown and plays on from there, for every player. The ticks after it are gone. Works
        /// while paused.
        /// </summary>
        public bool ContinueFromHere() => TravelCall(() => library.Continue(embed) != 0);

        /// <summary>
        /// The match's recording from its start, which another machine's editor can replay. Null if there is none.
        /// </summary>
        public byte[] Recording()
        {
            if (embed == IntPtr.Zero) return null;
            uint size = 0;
            var bytes = library.Recording(embed, &size);
            if (bytes == null || size == 0) return null;
            var copy = new byte[size];
            Marshal.Copy((IntPtr)bytes, copy, 0, (int)size);
            return copy;
        }

        /// <summary>
        /// Writes the match's recording to a file. False if nothing was recorded or the file can't be written.
        /// </summary>
        public bool SaveRecording(string path)
        {
            var bytes = Recording();
            if (bytes == null) return false;
            try
            {
                System.IO.File.WriteAllBytes(path, bytes);
                return true;
            }
            catch (Exception e)
            {
                Debug.LogError($"Purr: can't write the recording to {path}: {e.Message}", this);
                return false;
            }
        }

        // Shows a recording, from its first tick, paused: this build makes each tick again as it's shown, and checks its
        // world against the recording's (travel.differs). The match, if any, pauses meanwhile. False, saying why in
        // travel.refused, for bytes that aren't a recording, one of another data layout, or a match that can't pause.
        /// <summary>
        /// Shows a recording from its first tick, paused. The match, if there is one, pauses meanwhile. False if it
        /// can't be shown, and <c>travel.refused</c> says why.
        /// </summary>
        public bool Replay(byte[] recording)
        {
            if (embed == IntPtr.Zero || recording == null || recording.Length == 0) return false;
            bool done;
            fixed (byte* p = recording) done = library.Replay(embed, p, (uint)recording.Length) != 0;
            fixed (PurrTravel* t = &travelNow) library.Travel(embed, t);
            return done;
        }

        /// <summary>
        /// Shows a recording from a file, paused at its first tick. False if it can't be read or shown.
        /// </summary>
        public bool ReplayFile(string path)
        {
            byte[] bytes;
            try
            {
                bytes = System.IO.File.ReadAllBytes(path);
            }
            catch (Exception e)
            {
                Debug.LogError($"Purr: can't read the recording {path}: {e.Message}", this);
                return false;
            }
            return Replay(bytes);
        }

        /// <summary>Goes back from a recording to the match, paused where it was.</summary>
        public void EndReplay() => TravelCall(() =>
        {
            library.ReplayEnd(embed);
            return true;
        });

        // A time travel call, and its state read again at once
        bool TravelCall(Func<bool> call)
        {
            if (embed == IntPtr.Zero) return false;
            var done = call();
            fixed (PurrTravel* p = &travelNow) library.Travel(embed, p);
            return done;
        }

        // Session calls, as local code's, done at once: false when one does nothing, which the Console says (the game's
        // own warning, purr_embed_request). `text` is a room's code
        // (Join), an address (Connect), a scene's name (Start) or a message (Kick, KickAll, Ban); `number` a port
        // (Open, Connect) or a player's number (Kick, Ban, Unban). Game C# writes Session.Open() and the rest, in
        // the simulation's own code or in plain C#, where it is taken at the frame's turn (Ask, below).
        /// <summary>
        /// Makes a session call from plain C#, like opening a match. <c>Session.Open()</c> and the others are the usual
        /// way. False if it does nothing, and the Console says why.
        /// </summary>
        public bool Request(PurrRequest kind, string text = null, uint number = 0) => Requested(kind, text, number) != 0;

        // Start's `number` for a match this machine runs with no player of its own in it (PURR_START_UNPLAYED)
        internal const uint Unplayed = 1;

        /// <summary>Whether this machine runs the match with no player of its own in it, as a server does.</summary>
        public bool unplayed => embed != IntPtr.Zero && statusNow.server != 0 && statusNow.player == 0 && state == PurrSessionState.Connected;

        // ...with the request's own number, which its end is told by (PurrRunner.Session.cs): 0 where it does nothing
        uint Requested(PurrRequest kind, string text, uint number)
        {
            if (embed == IntPtr.Zero) return 0;
            PurrEmbedStatus before = default;
            if (kind == PurrRequest.Open) // A start held already has its scenes
            {
                library.FrameReady(embed, 1);
                library.Status(embed, &before);
                SayTakesCodes();
            }
            uint request;
            if (text == null) request = library.Request(embed, (uint)kind, null, number);
            else
            {
                var bytes = Encoding.UTF8.GetBytes(text + "\0");
                fixed (byte* p = bytes) request = library.Request(embed, (uint)kind, p, number);
            }
            var done = request != 0;
#if UNITY_WEBGL && !UNITY_EDITOR
            if (!done) Debug.LogWarning("Purr: " + Refused(), this); // Elsewhere it's among what the game says (Said)
#endif
            // Held for them, where it's Main's, or a Consensus room's: a join with a pass may be who opens it
            if (done && (kind == PurrRequest.Start || kind == PurrRequest.Join || (kind == PurrRequest.Open && before.startHeld == 0)))
                OpenWithStartScenes();
            if (done && kind == PurrRequest.Start && number == 0 && !matchHad && Application.isPlaying) Started?.Invoke(this);
            if (done && dedicatedConnect && kind == PurrRequest.Leave) dedicatedSeenActive = true;
            return request;
        }

        // ---- The match's network from Unity (purr/embed.h, "The match's network from the other program") ----

        // What plain C# asked of the session since the last frame began: Session.Open() and the rest in a method
        // Unity runs as it is (a button's handler), which PurrNet.Cheetah.PlainCSharp hands to the package's
        // runtime and that to here. Asked now, done at the frame's turn, in the order asked: as this runner's next
        // frame begins, which is where the same call made in a [View] method of the frame before was done (the end
        // of that frame), so the frame after the call is the first that runs with it either way. What came of it is this
        // runner's state, room, status.reason and message, and the game's local Connected and Disconnected handlers
        // hear it as they hear a view's; who awaits it is told by `done`, never null for one that is awaited. `scene`:
        // the level that takes the menu's place, by its path (null for none).
        internal struct Asked
        {
            public PurrRequest kind;
            public string member, text, scene;
            public uint number;
            public SessionDone done;
        }

        readonly List<Asked> sessionAsked = new List<Asked>();

        /// <summary>How many session calls from plain C# wait for the next frame.</summary>
        public int askedCount => sessionAsked.Count;

        internal void Ask(PurrRequest kind, string member, string text, uint number) =>
            Ask(new Asked { kind = kind, member = member, text = text, number = number });

        internal void Ask(Asked one)
        {
            var (kind, text, number) = (one.kind, one.text, one.number);
            if (waitingNow && kind == PurrRequest.Connect)
            {
                dedicatedConnect = true;
                dedicatedSeenActive = false;
                waitingNow = false;
                waitingNetwork = networkNow;
                networkNow = null;
                if (one.done != null) sessionAsked.Add(one); // Its game starts, and connects at its first frame
                else pendingConnect = FormatConnectArgument(text, number);
                Begin();
                return;
            }
            if (dedicatedConnect && kind == PurrRequest.Leave) dedicatedSeenActive = true;
            sessionAsked.Add(one);
        }

        // Session.Start(), Open() or Join() in a menu, before the first level: there is no runner yet, so it waits for the
        // one the level brings (LaterScene), whose first match it is. The last of them, as each is instead of the other.
        static readonly List<Asked> askedEarly = new List<Asked>();

        // One that says the level has a runner at once, which the menu gives way to (MakeInMenu)
        internal static void AskEarly(Asked one)
        {
            ForgetEarly();
            if (one.scene != null)
            {
                MakeInMenu(one);
                return;
            }
            PurrEarlyAsk.Watch();
            askedEarly.Add(one);
        }

        // Session.Leave() before the level: whether there was one to take back
        internal static bool ForgetEarly()
        {
            if (askedEarly.Count == 0) return false;
            var had = askedEarly[0];
            askedEarly.Clear();
            had.done?.Invoke(false, PurrDisconnect.Left, Replaced, "");
            return true;
        }

        internal static string AskedEarly => askedEarly.Count > 0 ? askedEarly[0].member : null;

        // No level came: the one who awaits it is told, else the Console says what it waits for, and it waits on
        internal static void NoLevelCame()
        {
            if (askedEarly.Count == 0) return;
            var early = askedEarly[0];
            const string none = "no scene with simulated objects is loaded, so there is no match yet.";
            if (early.done == null)
            {
                Debug.LogWarning($"Purr: {early.member}() is waiting for a level: {none} Load one with SceneManager.LoadScene, or call Session.Leave() to stop waiting.");
                return;
            }
            askedEarly.Clear();
            early.done(false, PurrDisconnect.Failed, $"{early.member}: {none} Pass the level to load, like scene: \"Race\", or load it with SceneManager.LoadScene.", "");
        }

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void ResetAskedEarly() => askedEarly.Clear(); // An editor that keeps its domain keeps statics

        internal static bool SceneLoading()
        {
            for (var i = 0; i < UnityEngine.SceneManagement.SceneManager.sceneCount; i++)
            {
                if (!UnityEngine.SceneManagement.SceneManager.GetSceneAt(i).isLoaded) return true;
            }
            return false;
        }

        // A start or an open asked for in no match while a scene loads waits for it: the match is started with that level.
        // So does a join with a pass, whose match starts with it where this player is the first there
        bool WaitsForLevel(Asked one)
        {
            if (one.scene != null || (one.kind == PurrRequest.Start && one.text != null)) return false; // It loads its own
            if (one.kind != PurrRequest.Open && one.kind != PurrRequest.Start && !(one.kind == PurrRequest.Join && IsPass(one.text))) return false;
            if (networkNow is IPurrNetworkScenes || !SceneLoading()) return false;
            PurrEmbedStatus now;
            library.Status(embed, &now);
            return now.startHeld == 0 && now.consensus == 0 && (PurrSessionState)now.state == PurrSessionState.Offline;
        }

        // A pass to a match a studio's server made (m_...), and no room's code, which is letters and digits
        internal static bool IsPass(string code) => code != null && code.TrimStart().StartsWith("m_", StringComparison.Ordinal);

        // The frame's turn: Frame calls it before anything else of a frame
        void TakeAsked()
        {
            // (Who awaits one that's refused is told here, and may ask another, or end this runner)
            while (sessionAsked.Count > 0 && embed != IntPtr.Zero)
            {
                var one = sessionAsked[0];
                if (WaitsForLevel(one)) return;
                sessionAsked.RemoveAt(0);
                Take(one);
                if (handLoaded.Count > 0 && embed != IntPtr.Zero) NextStartsWith(); // After a Session.Leave(): the next has the level
            }
        }

        // What carries the game's matches in the place of Purr's own rooms and ports, or null for those. As the
        // game starts, a runner that was given none takes the IPurrNetwork component beside it, else what
        // PurrNet.Cheetah.Transports finds (a PurrNet transport in the open scenes). Set while the game runs,
        // it carries the matches opened or joined from then on, and a match that was on the last one ends there,
        // saying why: nothing would carry it.
        /// <summary>
        /// What carries the game's matches in place of Purr's own rooms and ports, or null for those. A runner finds a
        /// PurrNet transport by itself. A match that was on another network ends.
        /// </summary>
        public IPurrNetwork network
        {
            get => networkNow;
            set
            {
                if (ReferenceEquals(networkNow, value)) return;
                var last = networkNow;
                networkNow = value;
                if (dedicatedConnect)
                {
                    waitingNetwork = null;
                    dedicatedConnect = dedicatedSeenActive = false;
                }
                if (embed == IntPtr.Zero) return;
                if (last != null)
                {
                    NetworkState(out var state);
                    if (state.ask != (uint)PurrNetworkAsk.Idle)
                    {
                        NetworkFailed(state.serial, PurrDisconnect.Failed,
                            "The match's network was replaced during the match (PurrRunner.network was set). Leave the match first, or set the network before opening or joining one.");
                    }
                    if (!(last is UnityEngine.Object gone) || gone != null) last.Stop(this);
                }
                library.NetworkSupply(embed, (byte)(value != null ? 1 : 0), Carries(value));
                library.NetworkSaysLost(embed, (byte)(value is IPurrNetworkSaysLost ? 1 : 0));
                takesCodesSaid = null;
                SayTakesCodes();
                GiveTickRate();
            }
        }

        IPurrNetwork networkNow;
        bool? takesCodesSaid; // What the embed was told of it last (SayTakesCodes)

        // Whether Session.Open's code is one of the network's, before anything opens a match
        void SayTakesCodes()
        {
            var takes = networkNow is IPurrNetworkTakesCodes names && names.TakesCodes;
            if (takesCodesSaid == takes) return;
            takesCodesSaid = takes;
            library.NetworkTakesCodes(embed, (byte)(takes ? 1 : 0));
        }

        IPurrNetwork FindOwnNetwork()
        {
            // (One that is enabled: as a scene loads, the runner starts before the others' OnEnable, and
            // isActiveAndEnabled says no until then)
            foreach (var beside in GetComponents<MonoBehaviour>())
            {
                if (beside is IPurrNetwork own && beside.enabled) return own;
            }
            return FindNetwork?.Invoke(this);
        }

        // What a network says it carries, as the embed takes it: 0 for anything, which is 1,200 bytes or more
        static uint Carries(IPurrNetwork of)
        {
            var bytes = of?.Datagram ?? 0;
            return bytes <= 0 || bytes > ushort.MaxValue ? 0u : (uint)bytes;
        }

        // The Consensus room of the match `serial` asked for, as lines (purr_embed_consensus_room): purr reaches it itself
        internal bool ConsensusRoom(uint serial, string route, int port, bool create)
        {
            if (embed == IntPtr.Zero) return false;
            fixed (byte* p = Encoding.UTF8.GetBytes(route + "\0"))
                return library.ConsensusRoom(embed, serial, p, (uint)port, (byte)(create ? 1 : 0)) != 0;
        }

        // The next change of who is in it, a bit each: 0 for none, or how the relay is reached (purr_embed_consensus_roster)
        internal uint ConsensusRoster(out ulong active, out ulong returning)
        {
            var players = stackalloc ulong[2];
            var way = embed != IntPtr.Zero ? library.ConsensusRoster(embed, players) : 0;
            active = players[0];
            returning = players[1];
            return way;
        }

        // What the match asks of the network now (purr_embed_network_of): what to do, and the serial that names it.
        /// <summary>For an <see cref="IPurrNetwork"/>: what the match asks of the network now.</summary>
        public void NetworkState(out PurrEmbedNetwork state)
        {
            state = default;
            if (embed == IntPtr.Zero) return;
            fixed (PurrEmbedNetwork* p = &state) library.Network(embed, p);
        }

        // Datagrams that arrived on the network `serial` asked for, as records of [u32 peer][u32 size][the datagram,
        // padded to 4 bytes], `size` bytes of them: how many the match took (purr_embed_network_in).
        /// <summary>
        /// For an <see cref="IPurrNetwork"/>: hands in the datagrams that arrived. Returns how many the match took.
        /// </summary>
        public uint NetworkIn(uint serial, byte[] records, int size)
        {
            if (embed == IntPtr.Zero || records == null || size <= 0 || size > records.Length) return 0;
            fixed (byte* p = records) return library.NetworkIn(embed, serial, p, (uint)size);
        }

        // The datagrams the match wrote since the last call, as the same records, or null: valid until the next
        // call of the runner's (purr_embed_network_out).
        /// <summary>
        /// For an <see cref="IPurrNetwork"/>: the datagrams the match wrote since the last call, or null. Valid until
        /// the next call.
        /// </summary>
        public byte* NetworkOut(out uint size)
        {
            uint bytes = 0;
            var records = embed != IntPtr.Zero ? library.NetworkOut(embed, &bytes) : null;
            size = records != null ? bytes : 0;
            return records;
        }

        // What others join this machine's match by, which Session.room says (purr_embed_network_address).
        /// <summary>
        /// For an <see cref="IPurrNetwork"/>: says what others join this machine's match with, which
        /// <c>Session.Room</c> then gives.
        /// </summary>
        public void NetworkAddress(uint serial, string text)
        {
            if (embed == IntPtr.Zero) return;
            var bytes = Encoding.UTF8.GetBytes((text ?? "") + "\0");
            fixed (byte* p = bytes) library.NetworkAddress(embed, serial, p);
        }

        // A connection was made, or ended: hosting, the machine at `peer`; joining, the host
        // (purr_embed_network_peer). False for a serial that is over and a peer nobody plays from.
        /// <summary>For an <see cref="IPurrNetwork"/>: says that a connection was made, or ended.</summary>
        public bool NetworkPeer(uint serial, uint peer, bool connected)
        {
            return embed != IntPtr.Zero && library.NetworkPeer(embed, serial, peer, (byte)(connected ? 1 : 0)) != 0;
        }

        // Whether all this machine sends in the match `serial` asked for arrives, once and in order, as over a WebSocket:
        // each datagram then goes once, with no copies for lost ones (purr_embed_network_reliable). Say it as the match's
        // network is up. Unsaid it's false.
        /// <summary>
        /// For an <see cref="IPurrNetwork"/>: says whether everything sent arrives, once and in order, as over a
        /// WebSocket.
        /// </summary>
        public void NetworkReliable(uint serial, bool reliable)
        {
            if (embed != IntPtr.Zero) library.NetworkReliable(embed, serial, (byte)(reliable ? 1 : 0));
        }

        // The network can't carry the match `serial` asked for: it ends on this machine, and the game's
        // Disconnected handler hears `reason` and `message` (purr_embed_network_failed). False for a serial that is over.
        /// <summary>
        /// For an <see cref="IPurrNetwork"/>: ends the match on this machine, because the network can't carry it.
        /// </summary>
        public bool NetworkFailed(uint serial, PurrDisconnect reason, string message)
        {
            if (embed == IntPtr.Zero) return false;
            var bytes = Encoding.UTF8.GetBytes((message ?? "") + "\0");
            fixed (byte* p = bytes) return library.NetworkFailed(embed, serial, (uint)reason, p) != 0;
        }

        // Hosting a game whose matches change hands (settings { hostMigration = true; }, which the state's
        // `migrates` says): the machine at `peer` takes the match over when this one goes, and `where` is what every
        // player is told to find it by, up to 28 letters and digits that the network of the same code reads back
        // on each of them (the state's `text`, with `moved`). Null or "" names nobody: a host that goes then ends
        // its match for everyone, as where matches don't change hands. False for a serial that is over, a game
        // whose matches don't change hands, text that isn't such a place, and a peer whose player isn't in the
        // match with its world yet: ask again (purr_embed_network_place).
        /// <summary>
        /// For an <see cref="IPurrNetwork"/>: says who takes the match over when this host leaves, and where players
        /// find it.
        /// </summary>
        public bool NetworkPlace(uint serial, uint peer, string where)
        {
            if (embed == IntPtr.Zero) return false;
            var bytes = Encoding.UTF8.GetBytes((where ?? "") + "\0");
            fixed (byte* p = bytes) return library.NetworkPlace(embed, serial, peer, p) != 0;
        }

        // What the network calls this machine's own player, in a match this machine hosts, for a network that has
        // names of its own for its players (purr_embed_network_self): said whenever it changes, in a game or not, and
        // kept for the next game. A player of another machine is called by the peer its datagrams are handed in under.
        /// <summary>
        /// For an <see cref="IPurrNetwork"/>: says what number the network gives this machine's own player.
        /// </summary>
        public void NetworkSelf(uint number)
        {
            if (networkSelf == number) return;
            networkSelf = number;
            if (embed != IntPtr.Zero) library.NetworkSelf(embed, number);
        }

        uint networkSelf;

        // What the host's network calls the match's player `player` (a PlayerID's number: 1 and up), as the world this
        // frame shows has it on this machine: the match keeps it (the PurrEmbedPlayers every game has, purr/embed.h),
        // from the tick the player's join is heard, and after it left until the next player of its place joins. False
        // for a player the match never had, outside a match, and in the first frame it is asked in.
        /// <summary>
        /// The number the host's network gave a player of the match. False for a player the match never had, and in the
        /// first frame you ask.
        /// </summary>
        public bool PlayerNumber(uint player, out uint number)
        {
            number = 0;
            if (player == 0 || !Numbers()) return false;
            for (var i = 0; i < numbersCount; i++)
            {
                if (numbers[i * 2] != player) continue;
                number = numbers[i * 2 + 1];
                return true;
            }
            return false;
        }

        // The match's players and their numbers as this frame's packet has them, in `numbers` (a player, its number):
        // read once a packet. False outside a match, and in the first frame they are asked in.
        bool Numbers()
        {
            if (schema == null) return false;
            if (!ReferenceEquals(numbersSchema, schema))
            {
                numbersSchema = schema;
                numbersType = schema.TypeIndex("PurrEmbedPlayers");
                var field = numbersType >= 0 ? schema.Type(numbersType).Field("numbers") : null;
                numbersAt = field != null ? (int)field.offset : -1;
                numbersSerial = -1;
            }
            if (numbersType < 0 || numbersAt < 0 || !Ask(numbersType)) return false;
            if (numbersSerial != packetSerial)
            {
                numbersSerial = packetSerial;
                numbersCount = 0;
                var value = packet.Singleton((uint)numbersType, out _);
                byte* keys = null, values = null;
                var count = value != null ? PurrSetCodec<int>.Counted(packet, *(uint*)(value + numbersAt), 4, 4, out keys, out values) : 0;
                if (numbers.Length < count * 2) numbers = new uint[Math.Max(count * 2, numbers.Length * 2)];
                for (var i = 0; i < count; i++)
                {
                    numbers[i * 2] = ((uint*)keys)[i];
                    numbers[i * 2 + 1] = ((uint*)values)[i];
                }
                numbersCount = count;
            }
            return true;
        }

        PurrSchema numbersSchema;
        int numbersType = -1, numbersAt = -1, numbersSerial = -1, numbersCount;
        uint[] numbers = new uint[32];

        // A command, as local code's Send (PurrNet.Cheetah.Game's class of it): to the entity `target` shows, as local code's
        // entity.Send, or with none to the match. False for one that isn't the running build's, outside a match, text
        // that can't be sent, or one too big for a command: the Console says which.
        /// <summary>
        /// Sends a command to the entity <paramref name="target"/> shows, or to the match without one. False if it
        /// can't be sent, and the Console says why.
        /// </summary>
        public bool Send(PurrCommand command, GameObject target = null)
        {
            if (command == null) return false;
            if (embed == IntPtr.Zero || schema == null) return Taken(0, command.GetType().Name);
            var type = schema.TypeIndex(command.PurrName);
            writer ??= new PurrCommandWriter(this);
            writer.Reset();
            command.Pack(writer);
            var bytes = writer.Bytes(out var size);
            if (ShowsLocal(target, command.GetType())) return false;
            var to = EntityOf(target);
            fixed (byte* p = bytes) return Taken(library.Command(embed, (uint)type, to.birth, to.lineage, p, (uint)size), command.GetType().Name);
        }

        internal const string LocalTarget = "local target";

        // Whether `target` shows one of this machine's local entities, which no command goes to (a command is the
        // match's): said once a type this Play
        bool ShowsLocal(GameObject target, Type command)
        {
            if (target == null || !target.TryGetComponent<PurrEntity>(out var view) || view.runner != this || !view.showing || !view.local) return false;
            if (FirstRefusal(command, LocalTarget))
            {
                Debug.LogError($"Purr: {command.Name} wasn't sent, because {target.name} shows a local entity. Send it to a match entity, or to none for the whole match. Change a local entity with Set on its PurrEntity.", target);
            }
            return true;
        }

        PurrCommandWriter writer; // Written again by each command sent

        // A command whose value is written in place, as the schema lays it out (the post-processor's code, through
        // PurrIdentities): begun, its texts and lists held (each one's handle is what its field holds), and sent
        // from the `size` bytes at `value`, to the entity or with zeros to the match. Nothing is made for one.
        internal void CommandBegin()
        {
            writer ??= new PurrCommandWriter(this);
            writer.Reset();
        }

        internal uint CommandHold(string text) => writer.Text(text).handle;

        internal byte[] CommandItems(int bytes, out int start, out int handle) => writer.CommandItems(bytes, out start, out handle);

        internal bool CommandSend(int type, ulong birth, ulong lineage, byte* value, int size)
        {
            if (embed == IntPtr.Zero || schema == null) return false;
            writer.Raw(value, size);
            var bytes = writer.Bytes(out var packed);
            fixed (byte* p = bytes) return library.Command(embed, (uint)type, birth, lineage, p, (uint)packed) != 0;
        }

        /// <summary>
        /// Sends a command to the entity this component's GameObject shows. False if it can't be sent, and the Console
        /// says why.
        /// </summary>
        public bool Send(PurrCommand command, Component target)
        {
            return Send(command, target != null ? target.gameObject : null);
        }

        // A command by its method's name in C#, with as much before it as says which (Toss, Balls.Toss, Game.Balls.Toss),
        // or by its Purr name (Game.Balls_Toss), with its payload's values
        // in its order: what a call of the game's C# (PurrCommands.Toss(...), through PurrNet.Cheetah.Commands.Submit) and any
        // script send, to the entity `target` or with none to the match. Numbers, bools, enums, text, players, entities
        // (PurrNet.Cheetah.Entity, or an object showing one), vectors, colors, lists and arrays, and structs with the fields the
        // game's has are packed as the schema lays them out. False, saying why, for what can't be sent.
        /// <summary>
        /// Sends a command by its name, like <c>Toss</c>, with its values in order. Without a target it goes to the
        /// match. False if it can't be sent, and the Console says why.
        /// </summary>
        public bool SendCommand(string command, PurrEntityId target, object[] values)
        {
            if (embed == IntPtr.Zero || schema == null) return Taken(0, command);
            var type = CommandType(command);
            if (type < 0)
            {
                Debug.LogError($"Purr: the running build has no command `{command}`.", this);
                return false;
            }
            var laid = schema.types[type];
            values ??= Array.Empty<object>();
            if (values.Length != laid.fields.Length)
            {
                Debug.LogError($"Purr: `{command}` takes {laid.fields.Length} values, but got {values.Length}.", this);
                return false;
            }
            localWriter ??= new PurrLocalWriter(this);
            var into = localWriter.BeginField((int)laid.size);
            for (var i = 0; i < values.Length; i++)
            {
                var why = PurrCommandValues.Pack(into + laid.fields[i].offset, schema, laid.fields[i], values[i], localWriter);
                if (localWriter.Round) localWriter.RoundIn(laid.fields[i].name);
                if (why == null) continue;
                Debug.LogError($"Purr: `{command}`'s {laid.fields[i].name} {why}.", this);
                return false;
            }
            var packed = localWriter.Bytes(out var size);
            return Taken(library.Command(embed, (uint)type, target.birth, target.lineage, packed, localWriter.Alone ? laid.size : size), command);
        }

        // A command that plain C# sends by its name (PurrCommands.Toss(...), a component's `target.Heal(20)`), which goes to
        // the running match: null, once it's said that there is none
        internal static PurrRunner Sends(string command)
        {
            if (!ReferenceEquals(current, null) && current != null && current.running) return current;
            Debug.LogWarning($"Purr: `{command}` was called with no match running, so it wasn't sent.");
            return null;
        }

        // ...to the entity that a component's GameObject shows (PurrComponent.PurrSend)
        internal static void SendFrom(PurrComponent from, string command, object[] values)
        {
            var on = from.gameObject; // (Unity's own exception, for one destroyed)
            var runner = Sends(command);
            if (runner == null) return;
            var target = runner.EntityOf(on);
            if (!target.IsNull)
            {
                runner.SendCommand(command, target, values);
                return;
            }
            if (!FirstRefusal(from.GetType(), "no entity " + command)) return;
            var local = on.TryGetComponent<PurrEntity>(out var view) && view.runner == runner && view.showing && view.local;
            Debug.LogError(local
                ? $"Purr: `{command}` wasn't sent, because {on.name} shows a local entity. Send it to a match entity. Change a local entity with Set on its PurrEntity."
                : $"Purr: `{command}` wasn't sent, because {on.name} isn't in the running match. Call it on an object that is: one of the open scene's, or one the match spawned, not its prefab.", on);
        }

        // ...to one of this machine's local entities, which no command goes to (a command is the match's): refused, said once
        // a command this Play, and false. A match entity's handle is a PurrEntityId, which this never is.
        /// <summary>Always false: a command goes to the match, not to a local entity of this machine.</summary>
        public bool SendCommand(string command, PurrLocalEntityId target, object[] values)
        {
            if (FirstRefusal(typeof(PurrLocalEntityId), LocalTarget + " " + command))
            {
                Debug.LogError($"Purr: `{command}` wasn't sent, because its target is a local entity ({target}). Send it to a match entity, or to none for the whole match. Change a local entity with Set on its PurrEntity.", this);
            }
            return false;
        }

        // A command's value type, by its whole name or, where one command alone has it, its last part. Its Purr name has
        // its class in it (`Game.Balls_Toss`), so the C#'s `Game.Balls.Toss` is the same name, and `Toss` its last part.
        int CommandType(string name)
        {
            if (string.IsNullOrEmpty(name)) return -1;
            foreach (var c in schema.commands)
            {
                if (c.name == name) return c.type;
            }
            var found = -1;
            var part = "." + name.Replace('_', '.');
            foreach (var c in schema.commands)
            {
                if (("." + c.name.Replace('_', '.')).EndsWith(part, StringComparison.Ordinal)) found = found == -1 ? c.type : -2;
            }
            return found >= 0 && schema.Type(found)?.kind == "command" ? found : -1;
        }

        // A command's value as the schema lays it out: `T` is its Value (PurrTypeAttribute names it). False for a type
        // that's no command of the game's, or one holding text or lists.
        /// <summary>
        /// Sends a command's value to the match. False for a type that isn't a command of the game, or one with text or
        /// lists.
        /// </summary>
        public bool Send<T>(T value) where T : unmanaged
        {
            return Send(value, 0, 0);
        }

        /// <summary>Sends a command's value to an entity.</summary>
        public bool Send<T>(T value, PurrEntityRow target) where T : unmanaged
        {
            if (target.local)
            {
                if (FirstRefusal(typeof(T), LocalTarget))
                {
                    Debug.LogError($"Purr: {typeof(T).Name} wasn't sent, because its target is a local entity. Send commands to a match entity, or to none for the whole match.", this);
                }
                return false;
            }
            return Send(value, target.birth, target.lineage);
        }

        bool Send<T>(T value, ulong birth, ulong lineage) where T : unmanaged
        {
            if (embed == IntPtr.Zero || schema == null) return Taken(0, typeof(T).Name);
            var type = TypeOf<T>.Index(schema);
            return Taken(library.Command(embed, (uint)type, birth, lineage, &value, (uint)sizeof(T)), typeof(T).Name);
        }

        // What `T` is to the schema: a Value of purr's C# (PurrTypeAttribute names its type, laid out as the game's C
        // is), or a struct of the game's own C# (one it declares, by its name, or its namespace's and name, as the
        // lowering names it), read field by field where C# lays it out otherwise (PurrLayout)
        static class TypeOf<T> where T : unmanaged
        {
            static PurrSchema seen;
            static int index = -1;
            static int[] copies; // PurrLayout's, for a struct of the game's own; null: read whole
            public static readonly bool Local;
            static readonly string Name, Qualified;
            static readonly bool Own;

            static TypeOf()
            {
                var attribute = (PurrTypeAttribute)Attribute.GetCustomAttribute(typeof(T), typeof(PurrTypeAttribute));
                Name = attribute?.Name ?? typeof(T).Name;
                Local = attribute?.Local ?? false;
                Own = attribute == null;
                Qualified = typeof(T).Namespace != null ? typeof(T).Namespace + "." + typeof(T).Name : typeof(T).Name;
            }

            public static int Index(PurrSchema schema)
            {
                if (schema == null) return -1;
                if (schema != seen)
                {
                    seen = schema;
                    var i = schema.TypeIndex(Name);
                    if (i < 0 && Own) i = schema.TypeIndex(Qualified);
                    index = Local && i >= 0 ? schema.types[i].local : i;
                    copies = Own && index >= 0 ? PurrLayout.Plan(typeof(T), schema, index) : null;
                }
                return index;
            }

            // The schema's value of the type, `stride` bytes, as `T`: false for none, or a Value of another size
            public static bool Read(byte* bytes, uint stride, out T value)
            {
                value = default;
                if (bytes == null) return false;
                if (copies == null)
                {
                    if (stride != (uint)sizeof(T)) return false;
                    value = *(T*)bytes;
                    return true;
                }
                T read = default;
                PurrLayout.Copy(copies, bytes, stride, (byte*)&read);
                value = read;
                return true;
            }
        }
    }
}
