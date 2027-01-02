// The game and the embed linked into the player itself, where a system loads no library of an app's by name: iOS
// (purr unity --ios, whose sources Purr's build processor puts in the Xcode project), and a console's the same way
#if (UNITY_IOS || UNITY_TVOS || PURR_LINKED_GAME) && !UNITY_EDITOR
#define PURR_LINKED
#endif
// Only development players link the console export. Managed debug settings do not control the native library.
#pragma warning disable UAC0009
#if UNITY_EDITOR || DEVELOPMENT_BUILD || (UNITY_7000_0_OR_NEWER && DEBUG)
#define PURR_HAS_DEV_CONSOLE
#endif
#pragma warning restore UAC0009

using System;
using System.IO;
using System.Runtime.InteropServices;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // The embed's functions (purr/embed.h), from the library purr built for
    // this project. In the editor that's Library/Purr/purr_embed, loaded by
    // hand (a copy of it, so purr can write a new one while Unity runs), which
    // then loads the game's libraries purr builds beside it and swaps each new
    // one in. Called through function pointers: nothing is locked by DllImport.
    // PurrLibrary.g.cs has the functions, each by its name in purr/embed.h.
    public sealed unsafe partial class PurrLibrary : IDisposable
    {
        IntPtr handle;

#if UNITY_EDITOR
        // The editor explains which compiler was selected, including a developer override.
        public static Func<string> AbiMismatchHint;
#endif

#if PURR_HAS_DEV_CONSOLE
#if UNITY_WEBGL && !UNITY_EDITOR
        [DllImport("__Internal")] static extern byte* PurrWebConsole(byte* line, uint mode);
#endif
        internal string ConsoleLine(IntPtr embed, string line, uint mode)
        {
            fixed (byte* text = System.Text.Encoding.UTF8.GetBytes(line + "\0"))
            {
#if UNITY_WEBGL && !UNITY_EDITOR
                byte* answer = PurrWebConsole(text, mode);
#elif PURR_LINKED
                byte* answer = purr_embed_console(embed, text, mode);
#else
                byte* answer = purr_embed_console == null ? null : purr_embed_console(embed, text, mode);
#endif
                if (answer == null) return mode == 0 ? "Build the game with development tools to use the console." : "";
                int n = 0;
                while (answer[n] != 0) n++;
                return System.Text.Encoding.UTF8.GetString(answer, n);
            }
        }
#endif
#if UNITY_EDITOR
        // The matches a runner opens in PurrLay's Consensus rooms (PurrRunner.Consensus.cs): the editor alone registers
        // the builds a project's rooms take
        internal byte ConsensusUnregistered(IntPtr embed, byte* simulation, uint* players) => purr_embed_consensus_unregistered(embed, simulation, players);
        internal void ConsensusRegistered(IntPtr embed, byte* why) => purr_embed_consensus_registered(embed, why);
        internal byte* ConsensusRefusal(IntPtr embed) => purr_embed_consensus_refusal(embed);


        // Edits shared with everyone in a match (Editor/PurrMatchEdits.cs)
        internal byte* EditsNext(IntPtr embed) => purr_embed_edits_next(embed);
        internal byte EditsTake(IntPtr embed, byte* line) => purr_embed_edits_take(embed, line);
#endif

        public static string LibraryName =>
            Application.platform == RuntimePlatform.Android ? AndroidLibrary
            : Application.platform == RuntimePlatform.WindowsEditor || Application.platform == RuntimePlatform.WindowsPlayer
                ? "purr_embed.dll"
                : Application.platform == RuntimePlatform.OSXEditor || Application.platform == RuntimePlatform.OSXPlayer
                    ? "libpurr_embed.dylib"
                    : "libpurr_embed.so";

        // An Android player's one library: the game with the embed in it (purr unity --android), which Purr's build
        // processor puts among the app's native libraries, so the system finds it by its name
        public const string AndroidLibrary = "libpurr_game.so";

        // The suffix of a library on this machine, as purr names the game's.
        public static string LibrarySuffix => Path.GetExtension(LibraryName);

        // The folder of what purr builds for the project: in the editor Library/Purr, beside Assets, where a new
        // build of the game is swapped in as it comes; in a player, the build's StreamingAssets/Purr, where Purr's
        // build processor put the embed, the game's library ("game") and its pack.
        public static string BuildFolder =>
#if UNITY_EDITOR
            Path.Combine(ProjectFolder, "Library", "Purr");

        // This editor's own folder and the project's, the same but in a virtual player of Multiplayer Play Mode's.
        // Unity opens one in <project>/Library/VP/<id> with the project's Assets by a link and its Library by
        // -library-redirect, read only: it compiles no script and imports nothing, so it has no C# to lower and can't
        // build the game. It plays the main editor's build, which is what makes it the same game.
        // What it writes goes in its own folder.
        static string own, project;

        internal static string OwnFolder
        {
            get
            {
                if (own == null) FindProject();
                return own;
            }
        }

        internal static string ProjectFolder
        {
            get
            {
                if (project == null) FindProject();
                return project;
            }
        }

        internal static bool IsVirtualPlayer => ProjectFolder != OwnFolder;

        static void FindProject()
        {
            var folder = Path.GetDirectoryName(Application.dataPath) ?? ".";
            project = ProjectOf(folder, Environment.GetCommandLineArgs());
            own = folder;
        }

        // The project the editor started with `args` in `folder` is of
        internal static string ProjectOf(string folder, string[] args)
        {
            var at = Array.IndexOf(args, "-library-redirect");
            if (at < 0 || at + 1 >= args.Length) return folder;
            // From the virtual player's folder to the project's Library
            var library = Path.GetFullPath(Path.Combine(folder, args[at + 1])).TrimEnd('/', '\\');
            return Path.GetDirectoryName(library) ?? folder;
        }
#else
            Path.Combine(Application.streamingAssetsPath, "Purr");
#endif

        // The folder whose build Play runs: BuildFolder, but for the editor's optimized Play, whose build is beside it
        // (Editor/PurrOptimizedPlay.cs)
#if UNITY_EDITOR
        internal static Func<string> FindPlayFolder;
        internal static string PlayFolder => FindPlayFolder?.Invoke() ?? BuildFolder;
#else
        internal static string PlayFolder => BuildFolder;
#endif

        // Where a missing build is made
        internal const string BuildNow = "press Build now in Project Settings > PurrNet Cheetah and fix the errors in the Console";
#if UNITY_EDITOR
        internal static string BuildHint => IsVirtualPlayer ? "this virtual player plays the main editor's build: in the main editor, " + BuildNow : BuildNow;
#else
        internal static string BuildHint => BuildNow;
#endif

        // A player's game, linked in by hand: purr_host_library of its library, and its pack's bytes (unmanaged,
        // for the process's life, as the library is). Zero in the editor, whose embed loads the game's builds itself.
        public IntPtr Game { get; private set; }
        public IntPtr Pack { get; private set; }
        public int PackSize { get; private set; }

        // Opens the embed purr built in `folder`, or null after saying why in the Console.
        public static PurrLibrary Open(string folder)
        {
#if UNITY_WEBGL && !UNITY_EDITOR
            return OpenWeb();
#elif PURR_LINKED
            return OpenLinked();
#else
            if (Application.platform == RuntimePlatform.Android) return OpenWhole(AndroidLibrary);
            var built = Path.Combine(folder, LibraryName);
            if (!File.Exists(built))
            {
                Debug.LogError(Application.isEditor
                    ? $"Purr: {built} is missing, so the game isn't built. To build it, {BuildHint}."
                    : $"Purr: {built} isn't in this player, so the game can't run. {Rebuild}");
                return null;
            }
            var load = built;
            if (Application.isEditor)
            {
                // A copy of its own, named for when it was built, so purr can write the next one meanwhile
#if UNITY_EDITOR
                var loaded = Path.Combine(OwnFolder, "Library", "Purr", "loaded");
#else
                var loaded = Path.Combine(folder, "loaded");
#endif
                Directory.CreateDirectory(loaded);
                var stamp = File.GetLastWriteTimeUtc(built).Ticks;
                load = Path.Combine(loaded, Path.GetFileNameWithoutExtension(LibraryName) + "-" + stamp + LibrarySuffix);
                try
                {
                    if (!File.Exists(load)) File.Copy(built, load);
                }
                catch (IOException e)
                {
                    Debug.LogError($"Purr: can't copy {built} to load it: {e.Message}");
                    return null;
                }
            }
            var handle = NativeLoader.Load(load, out var error);
            if (handle == IntPtr.Zero)
            {
                Debug.LogError($"Purr: can't load {load}: {error}");
                return null;
            }
            var library = new PurrLibrary { handle = handle };
            if (!library.Bind() || (!Application.isEditor && !library.LinkGame(folder)))
            {
                library.Dispose();
                return null;
            }
            return library;
#endif
        }

#if !PURR_LINKED && (!UNITY_WEBGL || UNITY_EDITOR)
        // A player whose game and embed are one library, found by its name among the app's own (Android): the embed's
        // functions, the game's table and its pack, which is inside the library, are all its.
        static PurrLibrary OpenWhole(string name)
        {
            var handle = NativeLoader.Load(name, out var error);
            if (handle == IntPtr.Zero)
            {
                Debug.LogError($"Purr: can't load {name}: {error}. Build the player again with the PurrNet Cheetah package, for ARM64 or x86-64.");
                return null;
            }
            var library = new PurrLibrary { handle = handle };
            if (!library.Bind())
            {
                library.Dispose();
                return null;
            }
#if UNITY_ANDROID && !UNITY_EDITOR
            // Java gives a library the app's VM as it loads one (System.loadLibrary), and dlopen gives none: without it
            // the game has no TLS, and can open or join no room and fetch no https:// page (platform/src/android.c)
            var loaded = (delegate* unmanaged[Cdecl]<IntPtr, IntPtr, int>)NativeLoader.Find(handle, "JNI_OnLoad");
            if (loaded == null)
            {
                Debug.LogError($"Purr: {name} has no JNI_OnLoad, so the game can't use Android's TLS for online rooms. Build the player again.");
                library.Dispose();
                return null;
            }
            loaded(AndroidJNI.GetJavaVM(), IntPtr.Zero);
#endif
            var entry = (delegate* unmanaged[Cdecl]<IntPtr>)NativeLoader.Find(handle, "purr_host_library");
            var packed = (delegate* unmanaged[Cdecl]<ulong*, IntPtr>)NativeLoader.Find(handle, "purr_host_library_pack");
            library.Game = entry != null ? entry() : IntPtr.Zero;
            if (library.Game == IntPtr.Zero || packed == null)
            {
                Debug.LogError($"Purr: {name} has no purr_host_library, so it isn't a player's game library. Build the player again.");
                library.Dispose();
                return null;
            }
            ulong size = 0;
            library.Pack = packed(&size);
            library.PackSize = (int)Math.Min(size, int.MaxValue);
            return library;
        }

        // What puts a missing file of the game's back in a player: said wherever one is missing
        const string Rebuild = "Build the player again in Unity with the PurrNet Cheetah package, and keep its whole data folder (StreamingAssets/Purr holds the game).";

        // The file in a player's folder that says which purr built what is in it (PurrPlayerBuild writes it from the
        // build's own)
        public const string MadeByFile = "made-by";

        // A player's: the game's library and its pack, from `folder`.
        bool LinkGame(string folder)
        {
            var path = Path.Combine(folder, "game" + LibrarySuffix);
            if (!File.Exists(path))
            {
                Debug.LogError($"Purr: {path} isn't in this player, so the game can't run. {Rebuild}");
                return false;
            }
            var game = NativeLoader.Load(path, out var error);
            if (game == IntPtr.Zero)
            {
                Debug.LogError($"Purr: can't load {path} ({error}), so the game can't run. A library it needs may be missing next to it. {Rebuild}");
                return false;
            }
            var entry = (delegate* unmanaged[Cdecl]<IntPtr>)NativeLoader.Find(game, "purr_host_library");
            Game = entry != null ? entry() : IntPtr.Zero;
            if (Game == IntPtr.Zero)
            {
                Debug.LogError($"Purr: {path} has no purr_host_library, so it isn't a game library. {Rebuild}");
                return false;
            }
            // One build made the embed and the game, and its purr is said beside them. A game's library that says
            // another purr was put there from another build: its tables are another engine's, and nothing of it is
            // run.
            var maker = (delegate* unmanaged[Cdecl]<IntPtr>)NativeLoader.Find(game, "purr_host_library_made_by");
            var games = maker != null ? Marshal.PtrToStringAnsi(maker()) : null;
            var said = Path.Combine(folder, MadeByFile);
            if (File.Exists(said))
            {
                var by = File.ReadAllText(said).Trim();
                if (games != by)
                {
                    Game = IntPtr.Zero;
                    Debug.LogError($"Purr: {path} was built by purr {games ?? "of an unknown version"}, but the rest of this player by purr {by}, so the game can't run. Build the player again and replace all of its files.");
                    return false;
                }
            }
            // ...and the embed says which purr built it (purr_embed_built_by): one that was replaced, with the game
            // and `made-by` left as they were, would read the game's tables as another purr laid them out. The embed
            // takes a table it is handed as its own build's, so it is asked here.
            var hosts = Marshal.PtrToStringAnsi((IntPtr)purr_embed_built_by());
            if (hosts != null && games != hosts)
            {
                Game = IntPtr.Zero;
                Debug.LogError($"Purr: {Path.Combine(folder, LibraryName)} was built by purr {hosts}, but the game next to it ({path}) by purr {games ?? "of an unknown version"}, so the game can't run. Build the player again and replace all of its files.");
                return false;
            }
            var pack = Path.Combine(folder, "pack");
            if (File.Exists(pack))
            {
                var bytes = File.ReadAllBytes(pack);
                Pack = Marshal.AllocHGlobal(Math.Max(1, bytes.Length));
                Marshal.Copy(bytes, 0, Pack, bytes.Length);
                PackSize = bytes.Length;
            }
            return true;
        }

        bool Bind()
        {
            var lacks = FindAll();
            var abi = purr_embed_abi == null ? 0 : purr_embed_abi();
            if (abi != Abi)
            {
                var hint = "";
#if UNITY_EDITOR
                hint = AbiMismatchHint?.Invoke() ?? "";
#endif
                Debug.LogError($"Purr: {LibraryName} doesn't match this package (its ABI is {abi}, the package's {Abi}). Update the package and purr to matching versions.{hint}");
                return false;
            }
            if (lacks == "") return true;
            Debug.LogError($"Purr: {LibraryName} lacks {lacks}, which this package needs. Build the game again with a matching purr.");
            return false;
        }

        IntPtr Find(string name)
        {
            return NativeLoader.Find(handle, name);
        }
#endif

#if UNITY_WEBGL && !UNITY_EDITOR
        [DllImport("__Internal")] static extern int PurrWebWorkersCreate();
        [DllImport("__Internal")] static extern void PurrWebWorkersFrame();
        [DllImport("__Internal")] static extern void PurrWebWorkersDestroy();
        internal IntPtr OpenWorkers() => PurrWebWorkersCreate() == 0 ? IntPtr.Zero : new IntPtr(2);
        internal void PumpWorkers(IntPtr queue) => PurrWebWorkersFrame();
        internal void CloseWorkers(IntPtr queue) => PurrWebWorkersDestroy();
#else
#if PURR_LINKED
        [DllImport("__Internal")] static extern ulong purr_host_library_shape();
        internal IntPtr OpenWorkers() => purr_embed_workers_create(Game, purr_host_library_shape());
#else
        internal IntPtr OpenWorkers()
        {
            var game = PurrNative.GameLibrary();
            if (game == IntPtr.Zero) return IntPtr.Zero;
            var entry = (delegate* unmanaged[Cdecl]<IntPtr>)NativeLoader.Find(game, "purr_host_library");
            var shape = (delegate* unmanaged[Cdecl]<ulong>)NativeLoader.Find(game, "purr_host_library_shape");
            return entry == null || shape == null ? IntPtr.Zero : purr_embed_workers_create(entry(), shape());
        }
#endif
        internal void PumpWorkers(IntPtr queue) => purr_embed_workers_frame(queue);
        internal void CloseWorkers(IntPtr queue) => Destroy(queue);
#endif

        // purr/embed.h's calls. On the web they go to Purr's own program beside Unity's (Purr.jslib), which copies
        // input in and the packet, schema and status out.
#if UNITY_WEBGL && !UNITY_EDITOR
        internal IntPtr Create(PurrEmbedDesc* desc) => PurrWebCreate(desc);
        public void Destroy(IntPtr embed) => PurrWebDestroy();
        public void ReloadCheck(IntPtr embed) { }
        internal static readonly bool Steps = false; // Whether a frame can run on the simulation's own thread, which a page has none of
        public byte FrameFirst(IntPtr embed, float seconds, PurrEmbedInput* input, float width, float height) => 0;
        public byte FrameBegin(IntPtr embed, float seconds, PurrEmbedInput* input, float width, float height) => 0;
        public byte FrameReady(IntPtr embed, byte wait) => 1;
        public double Frame(IntPtr embed, float seconds, PurrEmbedInput* input, float width, float height)
        {
            if (PurrWebFrame(seconds, input, sizeof(PurrEmbedInput), width, height) == 0 || failureSaid) return 0;
            // The page's program stopped for a fault, and Unity goes on without it: this says why, once
            failureSaid = true;
            Debug.LogError("Purr: " + Marshal.PtrToStringUTF8((IntPtr)PurrWebFailure()));
            return 0;
        }
        bool failureSaid;
        public void Status(IntPtr embed, PurrEmbedStatus* status) => PurrWebStatus(status, sizeof(PurrEmbedStatus));
        public uint Request(IntPtr embed, uint kind, byte* text, uint port) => PurrWebRequest(kind, text, port);
        // Where the match's time goes is the editor's Profiler window's, which a page has none of
        public void Profile(IntPtr embed, byte on) { }
        public void ProfileClear(IntPtr embed) { }
        public byte* ProfileWindow(IntPtr embed, float seconds, uint* size)
        {
            *size = 0;
            return null;
        }
        internal void ProfileOf(IntPtr embed, PurrEmbedProfileTotals* totals) => *totals = default;
        public byte* View(IntPtr embed, uint* size) => PurrWebView(size);
        // `bits` holds what's read, then as many words again, the local entities shown (purr_embed_view_want's `local`), then
        // `prefabs` bits, those shown by the prefab they're the root of
        public void ViewWant(IntPtr embed, ulong* bits, uint types, uint prefabs) => PurrWebViewWant(bits, types, prefabs);
        public byte LateViews(IntPtr embed, PurrEntityId* entities, uint count, byte rebuild) => (byte)PurrWebLateViews(entities, count, rebuild);
        public void HearAgain(IntPtr embed, uint* events, uint count) => PurrWebHearAgain(events, count);
        public byte* ViewVerified(IntPtr embed, uint* size) => PurrWebViewVerified(size);
        public byte* Schema(IntPtr embed, uint* size) => PurrWebSchema(embed.ToInt32(), size);
        public byte Command(IntPtr embed, uint type, ulong birth, ulong lineage, void* value, uint size) =>
            (byte)PurrWebCommand(type, (uint)birth, (uint)(birth >> 32), (uint)lineage, (uint)(lineage >> 32), value, size);
        public byte Opening(IntPtr embed, uint type, void* value, uint size) => (byte)PurrWebOpening(type, value, size);
        internal byte HostCommand(IntPtr embed, uint type, void* value, uint size) => (byte)PurrWebHostCommand(type, value, size);
        public void Travel(IntPtr embed, PurrTravel* travel) => PurrWebTravel(travel, sizeof(PurrTravel));
        public byte* Recording(IntPtr embed, uint* size) => PurrWebRecording(size);
        public byte Replay(IntPtr embed, byte* data, uint size) => (byte)PurrWebReplay(data, size);
        internal byte* CheckpointSaveBytes(IntPtr embed, uint* size, PurrEmbedCheckpoint* made) => PurrWebCheckpointSave(size, made, sizeof(PurrEmbedCheckpoint));
        internal byte CheckpointLoadBytes(IntPtr embed, byte* bytes, uint size, PurrEmbedCheckpoint* made) => (byte)PurrWebCheckpointLoad(bytes, size, made, sizeof(PurrEmbedCheckpoint));
        // A page's console has what Purr's program says
        internal byte LogNext(IntPtr embed, PurrEmbedSaid* said) => 0;
        internal byte* Refused(IntPtr embed) => PurrWebRefused();
        internal byte* Words(IntPtr embed, uint kind) => PurrWebWords(kind);
        internal byte SessionNext(IntPtr embed, PurrEmbedSessionEvent* next) => (byte)PurrWebSessionNext(next, sizeof(PurrEmbedSessionEvent));
        internal uint PacketType(IntPtr embed, byte* name, byte* shape) => PurrWebPacketType(name, shape);
        internal byte HearPackets(IntPtr embed, uint* types, uint count) => (byte)PurrWebHearPackets(types, count);
        internal byte SendPacket(IntPtr embed, uint type, uint* players, uint count, byte* data, uint size) =>
            (byte)PurrWebSendPacket(type, players == null ? 1 : 0, players, count, data, size);
        internal int PacketNext(IntPtr embed, byte* packet) => PurrWebPacketNext(packet, 8 + (int)PurrPacketNumbers.Bytes);
        public byte LocalObject(IntPtr embed, uint type, uint offset, ulong birth, ulong lineage, uint item) =>
            (byte)PurrWebLocalObject(type, offset, (uint)birth, (uint)(birth >> 32), (uint)lineage, (uint)(lineage >> 32), item);
        public byte LocalValue(IntPtr embed, uint type, ulong birth, ulong lineage, void* value, uint size) =>
            (byte)PurrWebLocalValue(type, (uint)birth, (uint)(birth >> 32), (uint)lineage, (uint)(lineage >> 32), value, size);
        public byte LocalField(IntPtr embed, uint type, uint offset, ulong birth, ulong lineage, void* value, uint size) =>
            (byte)PurrWebLocalField(type, offset, (uint)birth, (uint)(birth >> 32), (uint)lineage, (uint)(lineage >> 32), value, size);
        public byte* ReadLocalField(IntPtr embed, uint type, uint offset, ulong birth, ulong lineage, uint* size) =>
            PurrWebReadLocalField(type, offset, (uint)birth, (uint)(birth >> 32), (uint)lineage, (uint)(lineage >> 32), size);
        // A work's number in two halves, as the page's numbers are 32 bits (Purr.jslib)
        public ulong Work(IntPtr embed, uint worker, uint priority, void* value, uint size)
        {
            uint high = 0;
            var low = PurrWebWork(embed.ToInt32(), worker, priority, value, size, &high);
            return low | (ulong)high << 32;
        }
        public int WorkResult(IntPtr embed, ulong work, byte** result, uint* size) => PurrWebWorkResult(embed.ToInt32(), (uint)work, (uint)(work >> 32), result, size);
        public ulong WorkNext(IntPtr embed)
        {
            uint high = 0;
            var low = PurrWebWorkNext(embed.ToInt32(), &high);
            return low | (ulong)high << 32;
        }
        public void WorkEnd(IntPtr embed, ulong work) => PurrWebWorkEnd(embed.ToInt32(), (uint)work, (uint)(work >> 32));
        public void WorkPriority(IntPtr embed, ulong work, uint priority) => PurrWebWorkPriority(embed.ToInt32(), (uint)work, (uint)(work >> 32), priority);
        // The state inspected and a debugger's change of the match are the editor's (PurrInspect): a page has neither
        public byte* Inspect(IntPtr embed, uint* size)
        {
            *size = 0;
            return null;
        }
        public byte MatchField(IntPtr embed, uint type, uint offset, ulong birth, ulong lineage, void* value, uint size) => 0;
        internal byte* MatchFixed(IntPtr embed) => null;
        public void Network(IntPtr embed, PurrEmbedNetwork* state) => PurrWebNetwork(state, sizeof(PurrEmbedNetwork));
        public void NetworkAddress(IntPtr embed, uint serial, byte* text) => PurrWebNetworkAddress(serial, text);
        internal byte ConsensusRoom(IntPtr embed, uint serial, byte* route, uint port, byte create) => (byte)PurrWebConsensusRoom(serial, route, port, create);
        internal uint ConsensusRoster(IntPtr embed, ulong* players) => PurrWebConsensusRoster(players);
        public byte NetworkFailed(IntPtr embed, uint serial, uint reason, byte* message) => (byte)PurrWebNetworkFailed(serial, reason, message);
        public byte NetworkPlace(IntPtr embed, uint serial, uint peer, byte* where) => (byte)PurrWebNetworkPlace(serial, peer, where);
        public uint NetworkIn(IntPtr embed, uint serial, byte* records, uint size) => PurrWebNetworkIn(serial, records, size);
        public byte* NetworkOut(IntPtr embed, uint* size) => PurrWebNetworkOut(size);
        // False until the page's program runs: said again then
        public bool Authenticates(IntPtr embed, byte on) => PurrWebAuthenticates(on) != 0;
        public void Prove(IntPtr embed, byte* proof, uint size) => PurrWebProve(proof, size);
        public void ProveFailed(IntPtr embed, byte* message) => PurrWebProveFailed(message);
        public byte CheckNext(IntPtr embed, PurrEmbedCheck* check)
        {
            *check = default;
            check->id = PurrWebCheckNext(&check->proof, &check->size);
            return (byte)(check->id != 0 ? 1 : 0);
        }
        public byte CheckAnswer(IntPtr embed, ulong id, byte* account, uint size, byte* message) =>
            (byte)PurrWebCheckAnswer((uint)id, account, size, message);

        [DllImport("__Internal")] static extern IntPtr PurrWebCreate(PurrEmbedDesc* desc);
        [DllImport("__Internal")] internal static extern int PurrWebLoaded();
        [DllImport("__Internal")] static extern void PurrWebDestroy();
        [DllImport("__Internal")] static extern int PurrWebFrame(float seconds, PurrEmbedInput* input, int size, float width, float height);
        [DllImport("__Internal")] static extern byte* PurrWebFailure();
        [DllImport("__Internal")] static extern void PurrWebStatus(PurrEmbedStatus* status, int size);
        [DllImport("__Internal")] static extern uint PurrWebRequest(uint kind, byte* text, uint port);
        [DllImport("__Internal")] static extern byte* PurrWebView(uint* size);
        [DllImport("__Internal")] static extern void PurrWebViewWant(ulong* bits, uint types, uint prefabs);
        [DllImport("__Internal")] static extern int PurrWebLateViews(PurrEntityId* entities, uint count, byte rebuild);
        [DllImport("__Internal")] static extern void PurrWebHearAgain(uint* events, uint count);
        [DllImport("__Internal")] static extern byte* PurrWebViewVerified(uint* size);
        [DllImport("__Internal")] static extern byte* PurrWebSchema(int embed, uint* size);
        [DllImport("__Internal")] static extern int PurrWebCommand(uint type, uint birthLow, uint birthHigh, uint lineageLow, uint lineageHigh, void* value, uint size);
        [DllImport("__Internal")] static extern int PurrWebOpening(uint type, void* value, uint size);
        [DllImport("__Internal")] static extern int PurrWebHostCommand(uint type, void* value, uint size);
        [DllImport("__Internal")] static extern void PurrWebTravel(PurrTravel* travel, int size);
        [DllImport("__Internal")] static extern byte* PurrWebRecording(uint* size);
        [DllImport("__Internal")] static extern int PurrWebReplay(byte* data, uint size);
        [DllImport("__Internal")] static extern byte* PurrWebCheckpointSave(uint* size, PurrEmbedCheckpoint* made, int madeSize);
        [DllImport("__Internal")] static extern int PurrWebCheckpointLoad(byte* data, uint size, PurrEmbedCheckpoint* made, int madeSize);
        [DllImport("__Internal")] static extern byte* PurrWebRefused();
        [DllImport("__Internal")] static extern byte* PurrWebWords(uint kind);
        [DllImport("__Internal")] static extern int PurrWebSessionNext(PurrEmbedSessionEvent* next, int size);
        [DllImport("__Internal")] static extern uint PurrWebPacketType(byte* name, byte* shape);
        [DllImport("__Internal")] static extern int PurrWebHearPackets(uint* types, uint count);
        [DllImport("__Internal")] static extern int PurrWebSendPacket(uint type, int everyone, uint* players, uint count, byte* data, uint size);
        [DllImport("__Internal")] static extern int PurrWebPacketNext(byte* packet, int size);
        [DllImport("__Internal")] static extern int PurrWebLocalObject(uint type, uint offset, uint birthLow, uint birthHigh, uint lineageLow, uint lineageHigh, uint item);
        [DllImport("__Internal")] static extern int PurrWebLocalValue(uint type, uint birthLow, uint birthHigh, uint lineageLow, uint lineageHigh, void* value, uint size);
        [DllImport("__Internal")] static extern int PurrWebLocalField(uint type, uint offset, uint birthLow, uint birthHigh, uint lineageLow, uint lineageHigh, void* value, uint size);
        [DllImport("__Internal")] static extern byte* PurrWebReadLocalField(uint type, uint offset, uint birthLow, uint birthHigh, uint lineageLow, uint lineageHigh, uint* size);
        [DllImport("__Internal")] static extern uint PurrWebWork(int embed, uint worker, uint priority, void* value, uint size, uint* high);
        [DllImport("__Internal")] static extern int PurrWebWorkResult(int embed, uint low, uint high, byte** result, uint* size);
        [DllImport("__Internal")] static extern uint PurrWebWorkNext(int embed, uint* high);
        [DllImport("__Internal")] static extern void PurrWebWorkEnd(int embed, uint low, uint high);
        [DllImport("__Internal")] static extern void PurrWebWorkPriority(int embed, uint low, uint high, uint priority);
        [DllImport("__Internal")] static extern void PurrWebNetwork(PurrEmbedNetwork* state, int size);
        [DllImport("__Internal")] static extern void PurrWebNetworkAddress(uint serial, byte* text);
        [DllImport("__Internal")] static extern int PurrWebConsensusRoom(uint serial, byte* route, uint port, int create);
        [DllImport("__Internal")] static extern uint PurrWebConsensusRoster(ulong* players);
        [DllImport("__Internal")] static extern int PurrWebNetworkFailed(uint serial, uint reason, byte* message);
        [DllImport("__Internal")] static extern int PurrWebNetworkPlace(uint serial, uint peer, byte* where);
        [DllImport("__Internal")] static extern uint PurrWebNetworkIn(uint serial, byte* records, uint size);
        [DllImport("__Internal")] static extern byte* PurrWebNetworkOut(uint* size);
        [DllImport("__Internal")] static extern int PurrWebAuthenticates(byte on);
        [DllImport("__Internal")] static extern void PurrWebProve(byte* proof, uint size);
        [DllImport("__Internal")] static extern void PurrWebProveFailed(byte* message);
        [DllImport("__Internal")] static extern uint PurrWebCheckNext(byte** proof, uint* size);
        [DllImport("__Internal")] static extern int PurrWebCheckAnswer(uint id, byte* account, uint size, byte* message);

        // Purr's program on the page: it loads beside Unity's (PurrWebBuild put it in the page), and starts when
        // PurrRunner does.
        static PurrLibrary OpenWeb() => new PurrLibrary();
#else
#if PURR_LINKED
        [DllImport("__Internal")] static extern IntPtr purr_host_library();

        // The game linked into the player: its table, and its pack from the player's files, where Purr's build
        // processor put it (an iOS app's Data/Raw/Purr)
        static PurrLibrary OpenLinked()
        {
            if (purr_embed_abi() != Abi)
            {
                Debug.LogError($"Purr: the game in this player doesn't match this package (its ABI is {purr_embed_abi()}, the package's {Abi}). Update the package and purr to matching versions, then build the player again.");
                return null;
            }
            var library = new PurrLibrary { Game = purr_host_library() };
            var pack = Path.Combine(BuildFolder, "pack");
            if (File.Exists(pack))
            {
                var bytes = File.ReadAllBytes(pack);
                library.Pack = Marshal.AllocHGlobal(Math.Max(1, bytes.Length));
                Marshal.Copy(bytes, 0, library.Pack, bytes.Length);
                library.PackSize = bytes.Length;
            }
            return library;
        }
#endif

        internal IntPtr Create(PurrEmbedDesc* desc) => purr_embed_create(desc);
        public void Destroy(IntPtr embed) => purr_embed_destroy(embed);
        public double Frame(IntPtr embed, float seconds, PurrEmbedInput* input, float width, float height) =>
            purr_embed_frame(embed, seconds, input, width, height);
        internal static readonly bool Steps = Environment.ProcessorCount > 1;
        public byte FrameFirst(IntPtr embed, float seconds, PurrEmbedInput* input, float width, float height) =>
            purr_embed_frame_first(embed, seconds, input, width, height);

        public byte FrameBegin(IntPtr embed, float seconds, PurrEmbedInput* input, float width, float height) =>
            purr_embed_frame_begin(embed, seconds, input, width, height);
        public void Status(IntPtr embed, PurrEmbedStatus* status) => purr_embed_status_of(embed, status);
        public uint Request(IntPtr embed, uint kind, byte* text, uint port) => purr_embed_request(embed, kind, text, port);
        public byte* ProfileWindow(IntPtr embed, float seconds, uint* size) => purr_embed_profile_window(embed, seconds, size);
        internal void ProfileOf(IntPtr embed, PurrEmbedProfileTotals* totals) => purr_embed_profile_of(embed, totals);
        public byte* View(IntPtr embed, uint* size) => purr_embed_view(embed, size);
        // What of the match the packet carries from here on: a bit for each of the schema's first `types` types
        public void ViewWant(IntPtr embed, ulong* bits, uint types, uint prefabs) =>
            purr_embed_view_want(embed, bits, types, bits != null ? bits + ((types + 63) >> 6) : null, bits != null && prefabs > 0 ? bits + ((types + 63) >> 6) * 2 : null, prefabs);
        // The game's [Embed] views run after the scripts' own of the frame (for `entities` when non-null, else all),
        // rebuilding the packet only when `rebuild` is non-zero: 0 where none ran
        public byte LateViews(IntPtr embed, PurrEntityId* entities, uint count, byte rebuild) => purr_embed_late_views(embed, entities, count, rebuild);
        // The last frame's events, by their places, that the next one's packet has again (PurrHeard.Again)
        public void HearAgain(IntPtr embed, uint* events, uint count) => purr_embed_hear_again(embed, events, count);
        // The last frame's packet of the confirmed world, for a [Verified] value of a plain view: null where there's none
        public byte* ViewVerified(IntPtr embed, uint* size) => purr_embed_view_verified(embed, size);
        public byte* Schema(IntPtr embed, uint* size) => purr_embed_schema(embed, size);
        public byte Command(IntPtr embed, uint type, ulong birth, ulong lineage, void* value, uint size) =>
            purr_embed_command(embed, type, birth, lineage, value, size);
        // A command of this machine's own to the match it runs, with no player for its sender: 0 where it runs none
        internal byte HostCommand(IntPtr embed, uint type, void* value, uint size) => purr_embed_host_command(embed, type, value, size);
        // A command the match's start opens with, while the start is held (PurrEmbedDesc.startHeld): 0 where it isn't
        public byte Opening(IntPtr embed, uint type, void* value, uint size) => purr_embed_opening(embed, type, value, size);
        // ...and what it has been given so, for a server's matches to start with: how many bytes. The start is let go
        internal uint OpeningTake(IntPtr embed, byte* bytes, uint room) => purr_embed_opening_take(embed, bytes, room);
        public void Travel(IntPtr embed, PurrTravel* travel) => purr_embed_travel_of(embed, travel);
        public byte* Recording(IntPtr embed, uint* size) => purr_embed_recording(embed, size);
        public byte Replay(IntPtr embed, byte* data, uint size) => purr_embed_replay(embed, data, size);
        // purr_embed_checkpoint_save and purr_embed_checkpoint_go: the match saved as a file, and the game started
        // again from one, with what came of it in `made`; then the same in memory
        internal byte CheckpointSave(IntPtr embed, byte* folder, byte* name, PurrEmbedCheckpoint* made) => purr_embed_checkpoint_save(embed, folder, name, made);
        internal byte CheckpointGo(IntPtr embed, byte* folder, byte* name, PurrEmbedCheckpoint* made) => purr_embed_checkpoint_go(embed, folder, name, made);
        internal byte* CheckpointSaveBytes(IntPtr embed, uint* size, PurrEmbedCheckpoint* made) => purr_embed_checkpoint_save_bytes(embed, size, made);
        internal byte CheckpointLoadBytes(IntPtr embed, byte* bytes, uint size, PurrEmbedCheckpoint* made) => purr_embed_checkpoint_load_bytes(embed, bytes, size, made);
        // purr_embed_log_next: the next line the game and its host said, with an embed or with none. 0 for no more
        internal byte LogNext(IntPtr embed, PurrEmbedSaid* said) => purr_embed_log_next(embed, said);
        // purr_embed_refused: why the last command, value or request did nothing, "" where it was taken
        internal byte* Refused(IntPtr embed) => purr_embed_refused(embed);
        // purr_embed_words: what the match or time travel does now, for a window
        internal byte* Words(IntPtr embed, uint kind) => purr_embed_words(embed, kind);
        // purr_embed_session_next: the next thing that became of the session. 0 for no more
        internal byte SessionNext(IntPtr embed, PurrEmbedSessionEvent* next) => purr_embed_session_next(embed, next);
        // Packets between players' machines (purr_embed_packet_type and the calls after it), to everyone else with no
        // `players`. The next that came is its sender and its type, a uint each, then its bytes: how many in all, 0 for none
        internal uint PacketType(IntPtr embed, byte* name, byte* shape) => purr_embed_packet_type(embed, name, shape);
        internal byte HearPackets(IntPtr embed, uint* types, uint count) => purr_embed_hear_packets(embed, types, count);
        internal byte SendPacket(IntPtr embed, uint type, uint* players, uint count, byte* data, uint size) =>
            purr_embed_send_packet(embed, type, players, count, data, size);
        internal int PacketNext(IntPtr embed, byte* packet)
        {
            uint size = 0;
            var data = purr_embed_packet_next(embed, (uint*)packet, (uint*)packet + 1, &size);
            if (data == null) return 0;
            Buffer.MemoryCopy(data, packet + 8, PurrPacketNumbers.Bytes, size);
            return 8 + (int)size;
        }
        // purr_embed_local_object: one of Unity's own objects into a local field that holds one
        public byte LocalObject(IntPtr embed, uint type, uint offset, ulong birth, ulong lineage, uint item) =>
            purr_embed_local_object(embed, type, offset, birth, lineage, item);
        // purr_embed_local_value: a script's value into the game's local state (PurrRunner.Set, PurrEntity.Set)
        public byte LocalValue(IntPtr embed, uint type, ulong birth, ulong lineage, void* value, uint size) =>
            purr_embed_local_value(embed, type, birth, lineage, value, size);
        // purr_embed_local_field: a single field into the game's local state without touching sibling fields
        public byte LocalField(IntPtr embed, uint type, uint offset, ulong birth, ulong lineage, void* value, uint size) =>
            purr_embed_local_field(embed, type, offset, birth, lineage, value, size);
        // purr_embed_read_local_field: reads a single flat field or plain list back from the game's local state
        public byte* ReadLocalField(IntPtr embed, uint type, uint offset, ulong birth, ulong lineage, uint* size) =>
            purr_embed_read_local_field(embed, type, offset, birth, lineage, size);
        // Long work on the game's worker threads (purr/embed.h, purr_embed_work): started with its inputs as
        // purr_embed_local_value takes a value, its state and result asked for, the next that stopped being pending,
        // one ended, and one given another priority
        public ulong Work(IntPtr embed, uint worker, uint priority, void* value, uint size) => purr_embed_work(embed, worker, priority, value, size);
        public int WorkResult(IntPtr embed, ulong work, byte** result, uint* size) => purr_embed_work_result(embed, work, result, size);
        public ulong WorkNext(IntPtr embed) => purr_embed_work_next(embed);
        public void WorkEnd(IntPtr embed, ulong work) => purr_embed_work_end(embed, work);
        public void WorkPriority(IntPtr embed, ulong work, uint priority) => purr_embed_work_priority(embed, work, priority);
        // The whole state the last frame showed, as a packet of its own (purr_embed_inspect), a debugger's change of a
        // field of the match (purr_embed_match_field) and why it can make none now (purr_embed_match_fixed): the editor's
        // inspector (PurrRunner.Inspect)
        public byte* Inspect(IntPtr embed, uint* size) => purr_embed_inspect(embed, size);
        public byte MatchField(IntPtr embed, uint type, uint offset, ulong birth, ulong lineage, void* value, uint size) =>
            purr_embed_match_field(embed, type, offset, birth, lineage, value, size);
        internal byte* MatchFixed(IntPtr embed) => purr_embed_match_fixed(embed);
        public void Network(IntPtr embed, PurrEmbedNetwork* state) => purr_embed_network_of(embed, state);
        public void NetworkAddress(IntPtr embed, uint serial, byte* text) => purr_embed_network_address(embed, serial, text);
        internal byte ConsensusRoom(IntPtr embed, uint serial, byte* route, uint port, byte create) => purr_embed_consensus_room(embed, serial, route, port, create);
        internal uint ConsensusRoster(IntPtr embed, ulong* players) => purr_embed_consensus_roster(embed, players);
        public byte NetworkFailed(IntPtr embed, uint serial, uint reason, byte* message) => purr_embed_network_failed(embed, serial, reason, message);
        public byte NetworkPlace(IntPtr embed, uint serial, uint peer, byte* where) => purr_embed_network_place(embed, serial, peer, where);
        public uint NetworkIn(IntPtr embed, uint serial, byte* records, uint size) => purr_embed_network_in(embed, serial, records, size);
        public byte* NetworkOut(IntPtr embed, uint* size) => purr_embed_network_out(embed, size);
        public bool Authenticates(IntPtr embed, byte on) { purr_embed_authenticates(embed, on); return true; }
        public void Prove(IntPtr embed, byte* proof, uint size) => purr_embed_prove(embed, proof, size);
        public void ProveFailed(IntPtr embed, byte* message) => purr_embed_prove_failed(embed, message);
        public byte CheckNext(IntPtr embed, PurrEmbedCheck* check) => purr_embed_check_next(embed, check);
        public byte CheckAnswer(IntPtr embed, ulong id, byte* account, uint size, byte* message) => purr_embed_check_answer(embed, id, account, size, message);
#endif

        // The library stays loaded for the editor's life: a game running in it may hold memory and threads of it.
        public void Dispose()
        {
            handle = IntPtr.Zero;
        }
    }

    // LoadLibrary and dlopen, which Unity's Mono has no wrapper of.
    static class NativeLoader
    {
        public static IntPtr Load(string path, out string error)
        {
            error = null;
            IntPtr handle;
            if (Application.platform == RuntimePlatform.WindowsEditor || Application.platform == RuntimePlatform.WindowsPlayer)
            {
                // With the library's own folder searched for what it needs (LOAD_WITH_ALTERED_SEARCH_PATH): the
                // libraries a game's own C links are beside it, not beside the player's executable
                // (which Windows does for a whole path written with its own separators: Unity's paths have the other)
                var native = Path.GetFullPath(path).Replace('/', '\\');
                var code = 0;
                // One another program has open is waited for (100 times 20 ms): an antivirus reads a new library first
                for (var looked = 0; ; looked++)
                {
                    handle = LoadLibraryExW(native, IntPtr.Zero, 0x00000008);
                    if (handle != IntPtr.Zero) break;
                    code = Marshal.GetLastWin32Error();
                    if ((code != 32 && code != 33) || looked == 100) break;
                    System.Threading.Thread.Sleep(20);
                }
                if (handle == IntPtr.Zero)
                {
                    error = code == 126 ? "Windows error 126: it or a library it needs is missing"
                        : code == 193 ? "Windows error 193: it isn't a library for this CPU"
                        : code == 32 || code == 33 ? $"Windows error {code}: another program has it open, an antivirus maybe. Try again, and if it comes back, allow this folder in the antivirus"
                        : "Windows error " + code;
                }
                return handle;
            }
            handle = Application.platform == RuntimePlatform.OSXEditor || Application.platform == RuntimePlatform.OSXPlayer
                ? MacDlopen(path, 2) // RTLD_NOW
                : Application.platform == RuntimePlatform.Android ? AndroidDlopen(path, 2)
                : LinuxDlopen(path, 2);
            if (handle == IntPtr.Zero) error = DlError();
            return handle;
        }

        public static IntPtr Find(IntPtr handle, string name)
        {
            if (handle == IntPtr.Zero) return IntPtr.Zero;
            if (Application.platform == RuntimePlatform.WindowsEditor || Application.platform == RuntimePlatform.WindowsPlayer)
                return GetProcAddress(handle, name);
            return Application.platform == RuntimePlatform.OSXEditor || Application.platform == RuntimePlatform.OSXPlayer
                ? MacDlsym(handle, name)
                : Application.platform == RuntimePlatform.Android ? AndroidDlsym(handle, name)
                : LinuxDlsym(handle, name);
        }

        static string DlError()
        {
            var e = Application.platform == RuntimePlatform.OSXEditor || Application.platform == RuntimePlatform.OSXPlayer
                ? MacDlerror()
                : Application.platform == RuntimePlatform.Android ? AndroidDlerror()
                : LinuxDlerror();
            return e == IntPtr.Zero ? "unknown error" : Marshal.PtrToStringAnsi(e);
        }

        [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern IntPtr LoadLibraryExW(string path, IntPtr file, uint flags);

        [DllImport("kernel32", CharSet = CharSet.Ansi, ExactSpelling = true)]
        static extern IntPtr GetProcAddress(IntPtr module, string name);

        [DllImport("/usr/lib/libSystem.B.dylib", EntryPoint = "dlopen")]
        static extern IntPtr MacDlopen(string path, int flags);

        [DllImport("/usr/lib/libSystem.B.dylib", EntryPoint = "dlsym")]
        static extern IntPtr MacDlsym(IntPtr handle, string name);

        [DllImport("/usr/lib/libSystem.B.dylib", EntryPoint = "dlerror")]
        static extern IntPtr MacDlerror();

        [DllImport("libdl.so.2", EntryPoint = "dlopen")]
        static extern IntPtr LinuxDlopen(string path, int flags);

        [DllImport("libdl.so.2", EntryPoint = "dlsym")]
        static extern IntPtr LinuxDlsym(IntPtr handle, string name);

        [DllImport("libdl.so.2", EntryPoint = "dlerror")]
        static extern IntPtr LinuxDlerror();

        // Android's is libdl.so
        [DllImport("dl", EntryPoint = "dlopen")]
        static extern IntPtr AndroidDlopen(string path, int flags);

        [DllImport("dl", EntryPoint = "dlsym")]
        static extern IntPtr AndroidDlsym(IntPtr handle, string name);

        [DllImport("dl", EntryPoint = "dlerror")]
        static extern IntPtr AndroidDlerror();
    }
}
