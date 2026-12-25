using System.IO;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.Callbacks;
using UnityEditor.iOS.Xcode;

namespace PurrNet.Cheetah.Editor
{
    // An iOS player's game, into the Xcode project Unity makes for it. iOS loads no library of an app's by name, so
    // the game is linked into the player, and what compiles for iOS is Xcode, on a Mac: purr wrote the game, the
    // engine and the platform layer as sources with each file's flags (purr unity --ios: <built>/ios/Purr and its
    // sources.txt), and this adds them to the project as a static library of their own, PurrGame, which
    // UnityFramework links, so the project builds on a Mac that has no purr, whichever system exported it. A target
    // of their own because UnityFramework's files are all compiled with Unity's prefix header before them, whose
    // names (Apple's MacTypes.h among them) aren't the game's to avoid. Each file keeps its own flags there (Compiler
    // Flags in Xcode's Build Phases): -ffp-contract=off and -fno-fast-math among them, without which the game's
    // floats would differ from other machines' and its match would leave theirs. The game's pack goes among the
    // app's files (Data/Raw/Purr, which is the player's StreamingAssets/Purr), and Info.plist says why the app looks
    // for devices on the local network (a match's players on one Wi-Fi). An assembly of its own, compiled only while
    // iOS is the build target: Unity's Xcode editor code is there only with its iOS module.
    public static class PurrIosBuild
    {
        // Where the sources go in the Xcode project, from its root
        public const string Folder = "Libraries/Purr";
        // The static library the sources are built into, which UnityFramework links
        public const string Target = "PurrGame";

        [PostProcessBuild(100)]
        public static void OnPostprocessBuild(BuildTarget target, string path)
        {
            if (target != BuildTarget.iOS || !PurrPlayerBuild.HasGame) return;
            Place(Path.Combine(PurrPlayerBuild.FolderOf(BuildTarget.iOS), "ios"), path);
        }

        // Puts what purr wrote in `built` (its Purr folder and pack) into the Xcode project at `path`.
        public static void Place(string built, string path)
        {
            var from = Path.Combine(built, "Purr");
            var listed = Path.Combine(from, "sources.txt");
            if (!File.Exists(listed)) throw new BuildFailedException($"Purr: {from} has no sources for the iOS player. Fix the purr errors in the Console and build again.");
            var lines = File.ReadAllLines(listed);
            if (lines.Length == 0 || lines[0] != "purr sources 1")
            {
                throw new BuildFailedException($"Purr: {listed} was written by a different purr version. Update the package and purr to matching versions.");
            }
            var into = Path.Combine(path, Folder);
            if (Directory.Exists(into)) Directory.Delete(into, true); // An earlier build's, where Unity appends to a project
            Copy(from, into);

            var projectPath = PBXProject.GetPBXProjectPath(path);
            var project = new PBXProject();
            project.ReadFromFile(projectPath);
            var framework = project.GetUnityFrameworkTargetGuid();
            var game = project.TargetGuidByName(Target);
            if (game == null)
            {
                game = project.AddTarget(Target, ".a", "com.apple.product-type.library.static");
                project.AddSourcesBuildPhase(game);
                project.AddTargetDependency(framework, game);
                project.AddFileToBuildSection(framework, project.GetFrameworksBuildPhaseByTarget(framework), project.GetTargetProductFileRef(game));
            }
            // Its files alone, as purr says to compile them: no header before them, no modules, and nothing installed
            project.SetBuildProperty(game, "PRODUCT_NAME", Target);
            project.SetBuildProperty(game, "GCC_PREFIX_HEADER", "");
            project.SetBuildProperty(game, "GCC_PRECOMPILE_PREFIX_HEADER", "NO");
            project.SetBuildProperty(game, "CLANG_ENABLE_MODULES", "NO");
            project.SetBuildProperty(game, "SKIP_INSTALL", "YES");
            var sources = 0;
            for (var i = 1; i < lines.Length; i++)
            {
                if (lines[i].Length == 0) continue;
                var parts = lines[i].Split('\t');
                if (parts[0] == "framework" && parts.Length == 2)
                {
                    project.AddFrameworkToProject(framework, parts[1] + ".framework", false);
                }
                else if (parts[0] == "source" && parts.Length == 3)
                {
                    var file = Folder + "/" + parts[1];
                    if (!File.Exists(Path.Combine(path, file)))
                    {
                        throw new BuildFailedException($"Purr: {listed} lists {parts[1]}, which is missing. Build again.");
                    }
                    // `@` is the folder itself, wherever the project is built (quoted: its path may have spaces)
                    var words = parts[2].Split(' ');
                    for (var w = 0; w < words.Length; w++)
                    {
                        var at = words[w].IndexOf('@');
                        if (at >= 0) words[w] = words[w].Substring(0, at) + "\"$(SRCROOT)/" + Folder + words[w].Substring(at + 1) + "\"";
                    }
                    var flags = string.Join(" ", words);
                    var guid = project.FindFileGuidByProjectPath(file);
                    if (guid == null) guid = project.AddFile(file, file, PBXSourceTree.Source);
                    else project.RemoveFileFromBuild(game, guid); // Listed again with this build's flags
                    project.AddFileToBuildWithFlags(game, guid, flags);
                    sources++;
                }
                else
                {
                    throw new BuildFailedException($"Purr: {listed} has an unknown line (`{lines[i]}`). Update the package and purr to matching versions.");
                }
            }
            if (sources == 0) throw new BuildFailedException($"Purr: {listed} lists no files to compile. Build again.");
            project.WriteToFile(projectPath);

            // The pack, where a player's files are (Application.streamingAssetsPath), which PurrLibrary reads
            var raw = Path.Combine(path, "Data", "Raw", "Purr");
            Directory.CreateDirectory(raw);
            var pack = Path.Combine(built, "pack");
            var packed = Path.Combine(raw, "pack");
            if (File.Exists(pack)) File.Copy(pack, packed, true);
            else if (File.Exists(packed)) File.Delete(packed);

            LocalNetwork(Path.Combine(path, "Info.plist"));
        }

        // Players on one network reach each other directly (a host's address, a room's players): iOS asks the player
        // first, and refuses without the words it shows as it asks
        static void LocalNetwork(string path)
        {
            var plist = new PlistDocument();
            plist.ReadFromFile(path);
            var root = plist.root;
            if (root["NSLocalNetworkUsageDescription"] != null) return;
            root.SetString("NSLocalNetworkUsageDescription", "Finds and connects to players on your local network.");
            plist.WriteToFile(path);
        }

        static void Copy(string from, string into)
        {
            Directory.CreateDirectory(into);
            foreach (var file in Directory.GetFiles(from)) File.Copy(file, Path.Combine(into, Path.GetFileName(file)), true);
            foreach (var folder in Directory.GetDirectories(from)) Copy(folder, Path.Combine(into, Path.GetFileName(folder)));
        }
    }
}
