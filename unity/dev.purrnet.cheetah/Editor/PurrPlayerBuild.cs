using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.Build.Reporting;
using UnityEngine;
using UnityEngine.SceneManagement;
using Debug = UnityEngine.Debug;
using PurrNet.Cheetah.Unity;

namespace PurrNet.Cheetah.Editor
{
    // A player build of the project brings the game with it, with nothing done by hand (File > Build, a build
    // profile, BuildPipeline.BuildPlayer in a batch run). As the build starts, purr builds the game as a player has
    // it (purr unity --release, without DEBUG) into a folder of the project's Library that is kept from one
    // build to the next, so a build with nothing changed compiles nothing; then
    //
    // - a desktop player gets the embed, the game's library ("game"), its pack, the map and the schema in its
    //   StreamingAssets/Purr, where PurrLibrary looks (Unity copies them: nothing is written into Assets);
    // - a WebGL player gets Purr's program in its page (purr unity --web: purr-game.js, before Unity's own);
    // - an Android player gets the game's one library among the app's (Editor/Android: PurrAndroidBuild, an assembly
    //   of its own, compiled while Android is the build target);
    // - an iOS player gets the game as sources in its Xcode project (Editor/iOS: PurrIosBuild, likewise);
    // - and the first scene of every player gets a PurrBuilt: the Unity prefab of each prefab the game spawns, which
    //   Unity then builds in, and the map of which GameObject shows which entity.
    //
    // A project with the package and no game (no simulated class, no .purr file) builds as if the package weren't
    // there.
#pragma warning disable CS0618 // Unity 6000.0 has no other
    public sealed class PurrPlayerBuild : BuildPlayerProcessor, IProcessSceneWithReport, IPostprocessBuildWithReport
#pragma warning restore CS0618
    {
        public override int callbackOrder => 0;

        // What the player is for, which is what purr is asked to build
        internal enum Kind { Desktop, Web, Android, Ios }

        // A release build of a project's game compiles the engine's C once, optimized: the long one. After this
        // long purr is ended and the player's build fails, saying the command to run by hand.
        const int LimitSeconds = 1800;
        const int ConsoleIdentifier = 0x70757270; // "purp": what a player's build warned of, which the next one's takes away

        // The build going on, from PrepareForBuild to the build's end
        sealed class Going
        {
            public Kind kind;
            public string folder;     // Where purr built the player's game
            public string firstScene; // The build's first scene, or null where the build didn't say its scenes
            public string[] scenes;
            public bool development;  // It has what is [Dev] (IsDevelopment)
            public string placedFor;  // The build (its report's GUID) whose first scene has its PurrBuilt
#if PURR_PURRNET
            public bool hostedConsensus;
#endif
        }

        static Going going;

        /// <summary>How long purr took in the last player build, in seconds.</summary>
        public static double LastPurrSeconds { get; private set; }
        public static double LastSeconds { get; private set; }

        /// <summary>Whether the project has simulated code to build.</summary>
        public static bool HasGame
        {
            get
            {
                if (PurrCSharp.HasProjectCode || PurrBuild.HasSavedGame()) return true;
                // A game written as Purr alone: looked for only where no C# was lowered, once a player build
                return Directory.EnumerateFiles(Application.dataPath, "*.purr", SearchOption.AllDirectories).Any();
            }
        }

        /// <summary>The folder in Library for the game of a <paramref name="target"/> player.</summary>
        public static string FolderOf(BuildTarget target)
        {
            return Path.Combine(PurrSettings.ProjectFolder, "Library", "PurrPlayer", SystemOf(target));
        }

        // A build target's system, as PurrTargets names it, or Unity's own name for one purr builds nothing for
        static string SystemOf(BuildTarget target) =>
            target == BuildTarget.StandaloneWindows64 ? "windows" : target == BuildTarget.StandaloneLinux64 ? "linux"
            : target == BuildTarget.StandaloneOSX ? "macos" : target == BuildTarget.WebGL ? "web"
            : target == BuildTarget.Android ? "android" : target == BuildTarget.iOS ? "ios" : target.ToString();

        // This machine's own desktop: purr builds a game's library for it, and for Linux from every system
        static BuildTarget Native =>
            Application.platform == RuntimePlatform.WindowsEditor ? BuildTarget.StandaloneWindows64
            : Application.platform == RuntimePlatform.OSXEditor ? BuildTarget.StandaloneOSX
            : BuildTarget.StandaloneLinux64;

        internal static Kind KindOf(BuildTarget target)
        {
            return target == BuildTarget.WebGL ? Kind.Web : target == BuildTarget.Android ? Kind.Android : target == BuildTarget.iOS ? Kind.Ios : Kind.Desktop;
        }

        // The CPUs purr builds Android games for, as Unity and Android name them. x86-64 by its number: Unity 6000.6
        // builds no player for it any more and marks its name obsolete, and the Unity versions before it still do.
        internal static readonly (AndroidArchitecture architecture, string abi)[] AndroidCpus =
        {
            (AndroidArchitecture.ARM64, "arm64-v8a"), ((AndroidArchitecture)(1 << 3), "x86_64"),
        };

        public override void PrepareForBuild(BuildPlayerContext context)
        {
            going = null;
            LastSeconds = LastPurrSeconds = 0;
            if (!HasGame) return;
            var watch = Stopwatch.StartNew();
            var options = context.BuildPlayerOptions;
            var kind = KindOf(options.target);
            Refuse(options.target, kind);
            SaySlow(SlowWebBuild(kind, EditorUserBuildSettings.GetPlatformSettings("WebGL", "CodeOptimization")));
            PurrToolchain.Wait(); // The package's own purr, where it is still being fetched: the build waits for it
            var purr = PurrSettings.Find(out var where);
            if (purr == null) throw new BuildFailedException("Purr: " + where);
            PurrMatchSettings.Authenticator(out var nobody);
            if (nobody != null) throw new BuildFailedException("Purr: " + nobody);
            var folder = FolderOf(options.target);
            Directory.CreateDirectory(folder);
            // The C# of the game's types that goes into the player, as the project has it now
            var bound = GameHash(Path.Combine(PurrSettings.ProjectFolder, "Packages", "dev.purrnet.cheetah.generated", "PurrGame.cs"), "Hash = \"");
            var purrWatch = Stopwatch.StartNew();
            // The meshes of the game's MeshColliders the editor's last build named, exported for the player's build to
            // read: a player's build of one that isn't fails, saying so (PurrMeshes)
            PurrMeshes.Export();
            // A player has the scenes as they are saved, which Unity builds it from: purr reads no copy of the editor's
            // (PurrUnsaved), and the editor's next build writes them again. It has the settings as the editor does
            if (PurrUnsaved.WriteForPlayer()) PurrBuild.Changed();
            var development = IsDevelopment(options);
            Run(purr, where, folder, options.target, development);
            LastPurrSeconds = purrWatch.Elapsed.TotalSeconds;
            // The game's C# in the project is compiled into the player, and reads the match's values by the layout it
            // was written for. One written for another build of the game (purr in the editor hasn't built the last
            // change yet, or the C# in source control is older than the game) would read nothing in the player.
            var game = GameHash(Path.Combine(folder, "game-hash"), "");
            if (game != null && bound != null && game != bound)
            {
                throw new BuildFailedException(
                    "Purr: the C# in Packages/dev.purrnet.cheetah.generated was made for another build of the game. " +
                    "Press Build now in Project Settings > PurrNet Cheetah, let Unity compile, then build the player again. " +
                    "On a build server, first run the editor once with -executeMethod PurrNet.Cheetah.Editor.PurrBuild.Batch.");
            }
            var scenes = (options.scenes ?? Array.Empty<string>()).Where(s => !string.IsNullOrEmpty(s)).ToArray();
            WarnOfScenesLeftOut(folder, scenes);
            PlaceAgain(folder);
            if (kind == Kind.Desktop) context.AddAdditionalPathToStreamingAssets(Ships(folder), "Purr");
            going = new Going { kind = kind, folder = folder, development = development, firstScene = scenes.Length > 0 ? scenes[0].Replace('\\', '/') : null,
                scenes = scenes.Length > 0 ? scenes : EditorBuildSettings.scenes.Where(s => s.enabled).Select(s => s.path).ToArray() };
            LastSeconds = watch.Elapsed.TotalSeconds;
        }

        internal const string SlowSaid = "PurrNet.Cheetah.SlowWebBuildSaid"; // Once an editor session

        internal static void SaySlow(string slow)
        {
            if (slow == null || SessionState.GetBool(SlowSaid, false)) return;
            SessionState.SetBool(SlowSaid, true);
            Debug.LogWarning(slow);
        }

        // What a web build whose Code Optimization has link-time optimization says as it starts, or null. It's for a
        // release, and a developer who shares a test with others waits for it each time
        internal static string SlowWebBuild(Kind kind, string optimization) =>
            kind != Kind.Web || optimization == null || !optimization.EndsWith("LTO", StringComparison.Ordinal) ? null
            : "Purr: this web build uses link-time optimization, which can add 20 minutes or more. While you test, set Code Optimization to Shorter Build Time in the Web build profile (Build Settings before Unity 6), and change it back for a release.";

        // What can't be built here, said before anything is: a player without the game's
        // library for its system and CPU starts, and has no match
        static void Refuse(BuildTarget target, Kind kind)
        {
            var here = SystemOf(Native);
            if (kind == Kind.Desktop && !PurrTargets.Builds(SystemOf(target), here))
            {
                var elsewhere = target == BuildTarget.StandaloneOSX
                    ? "Build the macOS player on a Mac with Apple silicon and Xcode's command line tools."
                    : target == BuildTarget.StandaloneWindows64 ? "Build the Windows player on Windows."
                    : "Choose one of those in Build Profiles (or Build Settings).";
                var can = new[] { BuildTarget.StandaloneWindows64, BuildTarget.StandaloneLinux64, BuildTarget.StandaloneOSX, BuildTarget.WebGL, BuildTarget.Android, BuildTarget.iOS }
                    .Where(t => PurrTargets.Builds(SystemOf(t), here));
                throw new BuildFailedException($"Purr: this machine can't build {target} players, only {string.Join(", ", can)}. {elsewhere}");
            }
            if (kind == Kind.Desktop)
            {
                // The CPU the player is for, where this Unity asks for one
                var cpu = Architecture(target);
                var asks = cpu == null ? null : cpu.Equals("x64", StringComparison.OrdinalIgnoreCase) ? "x86_64"
                    : cpu.Equals("x64ARM64", StringComparison.OrdinalIgnoreCase) ? "universal" : cpu.ToLowerInvariant();
                if (asks != null && !PurrTargets.Cpus(SystemOf(target)).Contains(asks))
                {
                    var name = target == BuildTarget.StandaloneOSX ? "macOS" : target == BuildTarget.StandaloneLinux64 ? "Linux" : "Windows";
                    var pick = target == BuildTarget.StandaloneOSX ? "Intel 64-bit + Apple silicon" : "Intel 64-bit";
                    throw new BuildFailedException($"Purr: the {name} player is set to {cpu}, which isn't supported. In Build Profiles (or Build Settings), set Architecture to {pick}.");
                }
            }
            if (kind == Kind.Android)
            {
                // Each CPU the player is for needs the game's library for it, or the app starts with no game there
                var asked = PlayerSettings.Android.targetArchitectures;
                var ours = AndroidArchitecture.None;
                foreach (var (architecture, _) in AndroidCpus) ours |= architecture;
                if ((asked & ~ours) != 0)
                {
                    throw new BuildFailedException($"Purr: {asked & ~ours} isn't supported. In Player Settings > Other Settings > Target Architectures, select only ARM64 (and x86-64 if listed), with the IL2CPP scripting backend.");
                }
            }
        }

        // The CPU a desktop player is asked for, as Unity names it (x64, ARM64, x64ARM64 for a Mac's of both):
        // UserBuildSettings.architecture of the platform's module, which not every Unity has and an editor without
        // the module neither, so it is asked by name. Null where it doesn't say.
        static string Architecture(BuildTarget target)
        {
            var name = target == BuildTarget.StandaloneOSX ? "OSXStandalone" : target == BuildTarget.StandaloneLinux64 ? "LinuxStandalone" : "WindowsStandalone";
            foreach (var assembly in PurrLoadedAssemblies.All)
            {
                try
                {
                    var property = assembly.GetType($"UnityEditor.{name}.UserBuildSettings")
                        ?.GetProperty("architecture", System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.Public);
                    if (property != null) return property.GetValue(null)?.ToString();
                }
                catch (Exception)
                {
                    // An assembly that can't be read isn't Unity's module
                }
            }
            return null;
        }

        // Whether a player has what is [Dev]: with Unity's Development Build ticked, which defines DEVELOPMENT_BUILD. From
        // Unity 7 on the box changes no C#, and it's a player with DEBUG: the Debug Managed Code Variant's, or the
        // project's own symbol. The C# Unity compiles for it goes by the same symbols (PurrPostProcessor, PurrRunner).
        internal static bool IsDevelopment(BuildPlayerOptions options)
        {
#if UNITY_7000_0_OR_NEWER
            var target = options.subtarget == (int)StandaloneBuildSubtarget.Server && KindOf(options.target) == Kind.Desktop
                ? NamedBuildTarget.Server : NamedBuildTarget.FromBuildTargetGroup(BuildPipeline.GetBuildTargetGroup(options.target));
            return PlayerSettings.GetManagedCodeVariant(target) == ManagedCodeVariant.Debug
                || PlayerSettings.GetScriptingDefineSymbols(target).Split(';').Contains("DEBUG")
                || (options.extraScriptingDefines ?? Array.Empty<string>()).Contains("DEBUG");
#else
            return (options.options & BuildOptions.Development) != 0;
#endif
        }

        // Builds the player's game with purr, from the project's folder, into `folder`. Throws what purr said where
        // it doesn't build.
        static void Run(string purr, string where, string folder, BuildTarget target, bool development)
        {
            // A development build has what is [Dev], and any other player nothing of it (IsDevelopment)
            var dev = development ? " --dev" : "";
            var project = PurrSettings.ProjectFolder;
            var into = Relative(project, folder);
            var flag = PurrTargets.Flag(SystemOf(target));
            if (flag.Length > 0) flag = " " + flag;
            // What a desktop player ships of it, gathered in a folder Unity copies whole (Ships)
            var ships = KindOf(target) == Kind.Desktop ? $" --staged \"{Relative(project, Ships(folder))}\"" : "";
            // A batch build holds the project to the files of the Inspector's listeners it has (--batch): one out of
            // date is an error, where the editor's build writes it again
            var batch = Application.isBatchMode ? " --batch" : "";
            var heard = new PurrOutput();
            var built = PurrRun.Wait(purr, where, $"unity Assets -o \"{into}\" --assets Assets --release{dev}{flag}{ships}{batch}",
                "the player's game", LimitSeconds, heard, start =>
                {
                    start.EnvironmentVariables.Remove(PurrConsensusRegistration.PublisherVariable);
                    if (KindOf(target) == Kind.Android) GiveNdk(start);
                });
            if (!built) throw new BuildFailedException("Purr: the game didn't build, so the player wasn't built:\n" + heard.Text(true));
            PurrBuild.RemoveLocated(ConsoleIdentifier);
            foreach (var said in heard.messages) said.Log(ConsoleIdentifier);
        }

        // Tells purr of the NDK Unity builds Android players with, its own or the one picked in Preferences > External
        // Tools: purr looks only where Android's variables say and in Android Studio's SDK. A variable that is set stays.
        static void GiveNdk(ProcessStartInfo start)
        {
            foreach (var name in new[] { "ANDROID_NDK_HOME", "ANDROID_NDK_ROOT" })
            {
                if (start.EnvironmentVariables.ContainsKey(name) && !string.IsNullOrEmpty(start.EnvironmentVariables[name])) return;
            }
            var ndk = UnityNdk();
            if (!string.IsNullOrEmpty(ndk) && Directory.Exists(Path.Combine(ndk, "toolchains", "llvm", "prebuilt")))
            {
                start.EnvironmentVariables["ANDROID_NDK_ROOT"] = ndk;
            }
        }

        // AndroidExternalToolsSettings.ndkRootPath of Unity's Android module, asked by name as Architecture is: an
        // editor without the module has no such class. Null where it doesn't say.
        static string UnityNdk()
        {
            foreach (var assembly in PurrLoadedAssemblies.All)
            {
                try
                {
                    var property = assembly.GetType("UnityEditor.Android.AndroidExternalToolsSettings")
                        ?.GetProperty("ndkRootPath", System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.Public);
                    if (property != null) return property.GetValue(null) as string;
                }
                catch (Exception)
                {
                    // An assembly that can't be read isn't Unity's module
                }
            }
            return null;
        }

        static string Relative(string from, string path)
        {
            var root = Path.GetFullPath(from).TrimEnd('\\', '/') + Path.DirectorySeparatorChar;
            var full = Path.GetFullPath(path);
            return full.StartsWith(root, StringComparison.OrdinalIgnoreCase) ? full.Substring(root.Length).Replace('\\', '/') : full;
        }

        // A player loads only the scenes it was built with, and the match may load any of the project's that hold
        // entities
        //
        // And the match starts with one scene by itself: the first the project's own Scene List has on, which purr
        // reads from ProjectSettings/EditorBuildSettings.asset as it builds the game (UnityEngine.Begin in
        // Library/Purr/Unity.purr). One built with another list than the project's opens its own first scene and
        // loads the match's beside it. Each is said at the scene it is about, before the player is made. A list whose
        // first scene is a menu is fine: the match starts with the level it loads (PurrRunner.LaterScene).
        static void WarnOfScenesLeftOut(string folder, string[] scenes)
        {
            var listed = EditorBuildSettings.scenes.Where(s => s.enabled).Select(s => s.path).ToArray();
            var built = scenes.Length > 0 ? scenes.Select(s => s.Replace('\\', '/')).ToArray() : listed;
            var inBuild = new HashSet<string>(built);
            var game = SimulatedScenes(folder);
            // (A script that builds a list of its own is said below)
            if (built.SequenceEqual(listed) && ProfileScenes(game) is string wrong) throw new BuildFailedException(wrong);
            foreach (var path in game)
            {
                if (inBuild.Contains(path)) continue;
                Debug.LogWarning($"Purr: {path} has simulated objects but isn't in this build, so the player can't load it. Add it to File > Build Profiles > Scene List.", AssetDatabase.LoadMainAssetAtPath(path));
            }
            if (game.Length == 0) return;
            var start = ProjectScenes.FirstOrDefault(s => s.enabled)?.path; // The list purr reads
            var first = built.Length > 0 ? built[0] : null;
            if (start != null && first != start && Array.IndexOf(game, start) >= 0)
            {
                Debug.LogWarning($"Purr: this build opens {first}, but its match starts with {start}, the first scene in File > Build Profiles > Scene List. Build with that list, or put {first} first in it.",
                    AssetDatabase.LoadMainAssetAtPath(start));
            }
        }

        // The scenes with simulated objects, by the build in `folder`. (A scene's first node is the bake's own: one with
        // no other, a menu, has nothing simulated)
        static string[] SimulatedScenes(string folder) =>
            PurrUnityMap.Load(folder).assets.Where(asset => asset.scene && asset.nodes.Length > 1).Select(asset => asset.path).ToArray();

        // The project's Scene List, which purr reads. Unity 2022.3 has no Build Profiles, and that list alone.
        static EditorBuildSettingsScene[] ProjectScenes =>
#if UNITY_6000_0_OR_NEWER
            EditorBuildSettings.globalScenes;
#else
            EditorBuildSettings.scenes;
#endif

        // An active Build Profile may have a Scene List of its own, and purr builds the match from the project's
        // (ProjectSettings/EditorBuildSettings.asset): the scene it starts with, each one's buildIndex, and what
        // SceneManager.LoadScene finds. A profile's list the project's begins with is the same match with fewer levels
        // (a demo). Any other is an error, with what to set. Null for none, and where neither has a scene of `game`'s.
        internal static string ProfileScenes(string[] game)
        {
#if UNITY_6000_0_OR_NEWER
            var profile = UnityEditor.Build.Profile.BuildProfile.GetActiveBuildProfile();
            if (profile == null || !profile.overrideGlobalScenes) return null;
            var own = EditorBuildSettings.scenes.Where(s => s.enabled).Select(s => s.path).ToArray();
            var project = ProjectScenes.Where(s => s.enabled).Select(s => s.path).ToArray();
            if (own.SequenceEqual(project.Take(own.Length)) || !own.Concat(project).Any(game.Contains)) return null;
            string List(string[] scenes) => scenes.Length > 0 ? string.Join(", ", scenes) : "no scene";
            return $"Purr: the active Build Profile ({profile.name}) has a Scene List of its own, and the match is built from the project's. " +
                "In File > Build Profiles, set the same scenes in the same order in Scene List (above the profiles), or turn off the profile's own list." +
                $"\nThe profile has {List(own)}.\nThe project has {List(project)}.";
#else
            return null;
#endif
        }

        // ...said as Play begins: the match has the scenes open, and the next level or a player build would be wrong
        internal static void SayProfileScenes()
        {
#if UNITY_6000_0_OR_NEWER
            var profile = UnityEditor.Build.Profile.BuildProfile.GetActiveBuildProfile();
            if (profile == null || !profile.overrideGlobalScenes || !File.Exists(Path.Combine(PurrLibrary.BuildFolder, "unity.json"))) return;
            if (ProfileScenes(SimulatedScenes(PurrLibrary.BuildFolder)) is string wrong) Debug.LogError(wrong, profile);
#endif
        }

        // What a desktop player loads the game from, which Unity copies into its StreamingAssets as "Purr": purr puts the
        // files there as it builds (--staged), the embed, the game's library, its pack, the map, the schema and the
        // libraries the game's own C links
        static string Ships(string folder) => Path.Combine(folder, "ships");

        static bool Carries(PurrUnityMap.Asset asset) => asset.scene && asset.carried.Length > 0 && !string.IsNullOrEmpty(asset.path);

        // What PurrBuilt has in the player besides the scenes' own: the map, what it copied of other scenes, and the
        // project's settings for its rooms
        static string BuiltOf(string folder)
        {
            var map = Path.Combine(folder, "unity.json");
            var settings = PurrProjectSettings.instance;
            var text = File.Exists(map) ? File.ReadAllText(map) : "";
            var read = PurrUnityMap.Parse(text.Length > 0 ? text : "{}");
            var copied = read.assets.Where(Carries).Select(a => AssetDatabase.GetAssetDependencyHash(a.path).ToString());
#if PURR_UNITY_ANIMATION
            copied = copied.Concat(read.looks.Select(PurrAnimators.LooksOf));
#endif
            return Hash128.Compute(string.Join("\n", (int)settings.Hosting, PurrProjectKey.ResolveForBuild(settings.projectKey) ?? "", settings.region ?? "", PurrRunner.TestRoom, settings.telemetry,
                PurrTelemetryEditor.Version, PurrTelemetryEditor.Project, PurrMatchSettings.PlayersAuthenticator, (int)settings.consoleKey,
                text, string.Concat(copied))).ToString();
        }

        // Unity keeps the last build's scenes when none of their files changed, and calls no OnProcessScene. A project
        // linked since, another Hosting Mode or another map would then not be in the player, so where one changed Unity
        // forgets what the kept scenes were built of, and builds them again.
        static void PlaceAgain(string folder)
        {
            var stamp = Path.Combine(folder, "built");
            if (File.Exists(stamp) && File.ReadAllText(stamp) == BuiltOf(folder)) return;
            var cache = Path.Combine(PurrSettings.ProjectFolder, "Library", "PlayerDataCache");
            if (!Directory.Exists(cache)) return;
            foreach (var file in Directory.GetFiles(cache, "DataBuildDirtyInfo.json", SearchOption.AllDirectories)) File.Delete(file);
        }

        // Each scene of a player build as Unity builds it: the build's first gets what a player can't ask the
        // project for (PurrBuilt). Play in the editor comes here too, with no report, and reads the project itself.
        public void OnProcessScene(Scene scene, BuildReport report)
        {
            // Each scene of a player says as it's about to wake, for a level that takes another's place (PurrRunner.Levels.cs)
            if (HasGame && !EditorApplication.isPlayingOrWillChangePlaymode)
            {
                var wakes = new GameObject("PurrNet Cheetah (level)") { hideFlags = HideFlags.HideInHierarchy };
                SceneManager.MoveGameObjectToScene(wakes, scene);
                wakes.AddComponent<PurrLevelWakes>();
            }
            if (report == null || !BuildPipeline.isBuildingPlayer) return;
            var build = going;
            if (build == null)
            {
                // The scripts were loaded again since the build began (Unity switched the platform for it): what the
                // build is of is on disk
                if (!HasGame) return;
                var target = report.summary.platform;
                build = going = new Going { kind = KindOf(target), folder = FolderOf(target) };
            }
            var id = report.summary.guid.ToString();
#if PURR_PURRNET
            bool hosted = scene.GetRootGameObjects().Any(PurrConsensusRegistration.Hosted);
            PurrConsensusBuild.RecordScene(build.folder, scene.path, hosted);
            build.hostedConsensus |= hosted;
#endif
            PurrConsensusBuild.RecordRunners(build.folder, scene);
            if (build.placedFor == id) return;
            if (build.firstScene != null && scene.path.Replace('\\', '/') != build.firstScene) return;
            build.placedFor = id;
            var watch = Stopwatch.StartNew();
            var path = Path.Combine(build.folder, "unity.json");
            var text = File.Exists(path) ? File.ReadAllText(path) : "";
            var held = new GameObject("PurrNet Cheetah (build)");
            SceneManager.MoveGameObjectToScene(held, scene);
            var built = held.AddComponent<PurrBuilt>();
            built.map = text;
            if (build.development)
            {
                built.consolePanel = PurrBuilt.ConsolePanel;
                built.consoleStyle = PurrBuilt.ConsoleStyle;
                built.consoleKey = PurrProjectSettings.instance.consoleKey;
            }
            built.projectKey = PurrProjectKey.ResolveForBuild(PurrProjectSettings.instance.projectKey) ?? "";
            built.hostingMode = PurrProjectSettings.instance.Hosting;
            built.region = PurrProjectSettings.instance.region ?? "";
            built.testRoom = PurrRunner.TestRoom;
            built.authenticator = PurrMatchSettings.PlayersAuthenticator;
            built.telemetry = PurrProjectSettings.instance.telemetry;
            built.version = PurrTelemetryEditor.Version;
            built.telemetryProject = PurrTelemetryEditor.Project;
            var map = PurrUnityMap.Parse(text.Length > 0 ? text : "{}");
            foreach (var asset in map.assets)
            {
                if (asset.scene) continue;
                var prefab = AssetDatabase.LoadAssetAtPath<GameObject>(AssetDatabase.GUIDToAssetPath(asset.guid));
                if (prefab != null) built.prefabs.Add(new PurrPrefabLink { guid = asset.guid, prefab = prefab });
            }
            // Each scene's object that the match can have without its scene, for a player that joins after the scene went
            Transform copies = null;
            foreach (var asset in map.assets)
            {
                if (!Carries(asset) || build.scenes != null && !build.scenes.Any(s => s.Replace('\\', '/') == asset.path)) continue;
                if (copies == null)
                {
                    copies = new GameObject("Carried").transform;
                    copies.gameObject.SetActive(false);
                    copies.SetParent(held.transform, false);
                }
                PurrCarried.Copy(asset.path, asset.carried.Select(node => asset.nodes[node]), copies,
                    (at, copy) => built.carried.Add(new PurrPrefabLink { guid = PurrCarried.Key(asset.guid, at), prefab = copy }));
            }
            // Each ScriptableObject asset the game's data rows were baked from, which the player then has: plain C# is
            // handed it for its row (PurrIdentities)
            foreach (var data in map.data)
            {
                if (data?.rows == null) continue;
                foreach (var row in data.rows)
                {
                    var asset = row == null ? null : PurrBuilt.AssetOf(row.guid, row.file);
                    if (asset != null) built.assets.Add(new PurrAssetLink { guid = row.guid, file = row.file, asset = asset });
                }
            }
#if PURR_UNITY_ANIMATION
            foreach (var looks in map.looks)
            {
                if (PurrAnimators.Copies(looks) is { } clips) built.looks.Add(clips);
            }
#endif
            File.WriteAllText(Path.Combine(build.folder, "built"), BuiltOf(build.folder));
            LastSeconds += watch.Elapsed.TotalSeconds;
        }

        public void OnPostprocessBuild(BuildReport report)
        {
            var build = going;
            going = null;
            if (build == null) return;
            var watch = Stopwatch.StartNew();
            if (build.kind == Kind.Web) PlaceWeb(build.folder, report.summary.outputPath);
            string registered = null; // The project its PurrTransport registered it with
#if PURR_PURRNET
            // Unity still reports Unknown during successful postprocessing.
            if (build.hostedConsensus || PurrConsensusBuild.ReusedScene(build.folder, build.scenes))
                registered = RegisterConsensus(build.folder, report.summary.platform, build.development);
#endif
            RegisterRunners(build.folder, build.scenes, report.summary.platform, build.development, registered);
            LastSeconds += watch.Elapsed.TotalSeconds;
            // In the editor's log, not the Console, which is for what needs fixing
            Console.WriteLine($"[PurrNet Cheetah] the player's game: {LastSeconds:0.00} s of this build ({LastPurrSeconds:0.00} s of them purr's own)");
        }

        // The build's own Consensus rooms, with no PurrNet network (PurrRunner.hostingMode): a linked project's rooms take
        // it once it's registered, with each project once.
        static void RegisterRunners(string folder, string[] scenes, BuildTarget target, bool development, string registered)
        {
            var projects = PurrConsensusBuild.RunnerProjects(folder, scenes, out var unlinked);
            foreach (var project in projects)
            {
                if (project == registered) continue;
                RegisterConsensus(project, folder, target, development, "Session.Open() will be refused in it",
                    " If the game doesn't use Consensus, set Hosting Mode to Player Hosted in Project Settings > PurrNet Cheetah.");
            }
            if (unlinked) NoProject(target);
        }

        // A build whose hosting mode is Consensus, with no PurrNet project linked: it plays, and joins by address, but
        // its Session.Open() is refused. Said in the Console each build, and once an editor session in a window that
        // leads to the setting, since the Console's line is easy to miss in a build's own. A web build has rooms in a
        // temporary link, which is the way to try it with others: no window stops that.
        const string NoProjectSaid = "PurrNet.Cheetah.NoProjectSaid";

        static void NoProject(BuildTarget target)
        {
            if (target == BuildTarget.WebGL)
            {
                Debug.LogWarning("Purr: this web build has no PurrNet project, so it can open and join rooms only while it is published to a temporary link: node publish-game.mjs \"<build folder>\" " +
                                 "(https://purrnet.dev/publish-game.mjs), no account needed. For any other site, link a free project in Project Settings > PurrNet Cheetah and build again.");
                return;
            }
            const string what = "This build's hosting mode is Consensus, but no PurrNet project is linked, so it can't open or join rooms online: Session.Open() and Session.Join() will be refused in it. " +
                                "Rooms without a project work only in the editor and in a web build published to a temporary link. Playing alone and joining by address still work.";
            Debug.LogWarning("Purr: " + what + " Link a project in Project Settings > PurrNet Cheetah and build again, or set Hosting Mode to Player Hosted there.");
            if (Application.isBatchMode || SessionState.GetBool(NoProjectSaid, false)) return;
            SessionState.SetBool(NoProjectSaid, true);
            // After the build, not inside it
            EditorApplication.delayCall += () =>
            {
                if (EditorUtility.DisplayDialog("Link a PurrNet project to play online", what + " Linking a project is free and takes a moment. Then build again.", "Open Project Settings", "Not Now"))
                    SettingsService.OpenProjectSettings("Project/PurrNet Cheetah");
            };
        }

#if PURR_PURRNET
        // The project it went to, or null where none is linked
        static string RegisterConsensus(string folder, BuildTarget target, bool development)
        {
            var project = PurrConsensusRegistration.BuildProject;
            if (string.IsNullOrEmpty(project) && (!Application.isBatchMode ||
                Environment.GetEnvironmentVariable(PurrConsensusRegistration.PublisherVariable) == null))
            {
                // A game may still supply a key at runtime for an existing registration.
                Debug.LogWarning("Link the Player Builds project in Tools > PurrNet > PurrServices to register hosted consensus automatically. " +
                    "A runtime PurrTransport.projectKey requires this build to be registered for that project.");
                return null;
            }
            RegisterConsensus(project, folder, target, development, "its PurrTransport can't open a room",
                " If the game doesn't use Consensus, set the PurrTransport's Hosting Mode to Player Hosted.");
            return project;
        }
#endif

        // purr registers what it built into `folder` with a project, and sends the file its matches are watched with
        // where purrnet.dev asks for it (purr register). A warning, not a failed build: the game may open no room at all.
        static void RegisterConsensus(string project, string folder, BuildTarget target, bool development, string without, string otherwise)
        {
            var editor = PurrConsensusRegistration.CapturePlayer(project, out var why);
            string word = null;
            if (editor != null)
            {
                var replay = editor.canUpload ? " --replay Assets --assets Assets" + (development ? " --dev" : "") : " --no-replay";
                using var ends = new CancellationTokenSource(TimeSpan.FromSeconds(LimitSeconds));
                try
                {
                    if (!Application.isBatchMode) EditorUtility.DisplayProgressBar("PurrNet Cheetah", "Registering the build for Consensus", 0.9f);
                    (word, why) = editor.Register($"\"{folder}\" --platform {SystemOf(target)}{replay}", ends.Token).GetAwaiter().GetResult();
                }
                catch (OperationCanceledException)
                {
                    why = $"It was stopped after {LimitSeconds} seconds.";
                }
                finally
                {
                    if (!Application.isBatchMode) EditorUtility.ClearProgressBar();
                }
            }
            if (word == "replay") Debug.LogWarning("Purr: " + why); // Its rooms open
            else if (why != null) Debug.LogWarning($"Purr: this build isn't registered for Consensus, so {without}. {why}{otherwise}");
        }

        // A WebGL player's page gets Purr's program (purr-game.js: purr.js, the game's WebAssembly and its pack),
        // loaded before Unity's. Its threads need the page cross-origin isolated, as any Purr page's do: served with
        // Cross-Origin-Opener-Policy: same-origin and Cross-Origin-Embedder-Policy: require-corp.
        internal const string WebScript = "purr-game.js";

        static void PlaceWeb(string folder, string output)
        {
            var script = Path.Combine(folder, WebScript);
            if (!File.Exists(script)) throw new BuildFailedException($"Purr: {WebScript} is missing from {folder}. Build the player again.");
            File.Copy(script, Path.Combine(output, WebScript), true);
            var page = Path.Combine(output, "index.html");
            if (!File.Exists(page)) throw new BuildFailedException($"Purr: the WebGL build in {output} has no index.html. Use a WebGL template with one, or load {WebScript} before Unity's loader.");
            var html = File.ReadAllText(page);
            var tag = $"<script src=\"{WebScript}\"></script>";
            if (html.Contains(tag)) return;
            var head = html.IndexOf("</head>", StringComparison.OrdinalIgnoreCase);
            if (head < 0) throw new BuildFailedException($"Purr: the WebGL build's index.html has no </head>. Add {tag} to the template's head.");
            File.WriteAllText(page, html.Insert(head, tag + "\n"));
        }

        // The 16 hex digits after `before` in the file at `path` (a game's hash), in capitals, or null without them.
        internal static string GameHash(string path, string before)
        {
            if (!File.Exists(path)) return null;
            var text = File.ReadAllText(path);
            // The last of them: where the game's C# is written for two games, the editor's and a player's, the
            // player's comes second
            var at = before.Length > 0 ? text.LastIndexOf(before, StringComparison.Ordinal) : 0;
            if (at < 0 || at + before.Length + 16 > text.Length) return null;
            var hash = text.Substring(at + before.Length, 16).ToUpperInvariant();
            foreach (var c in hash)
            {
                if (!Uri.IsHexDigit(c)) return null;
            }
            return hash;
        }
    }
}
