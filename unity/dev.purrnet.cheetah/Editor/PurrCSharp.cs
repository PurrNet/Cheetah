using System.Collections.Generic;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEditor.Compilation;
using PurrNet.Cheetah.Kept;

namespace PurrNet.Cheetah.Editor
{
    // The game's C#: the analyzer beside PurrNet.Cheetah.Api's asmdef
    // (Runtime/Api/Analyzer) writes each assembly's Purr to Library/Purr/csharp/<assembly>.purr as Unity compiles it,
    // with what the bake reads of its simulated classes (<assembly>.identities.json) and where its lines came from
    // (<assembly>.purr.map), or <assembly>.none for one with no Purr code, and purr unity builds the .purr files with
    // the project's own (PurrBuild). A compile Unity's build cache answers runs no compiler, so these files may be of
    // other scripts than the assembly Unity has now, or not there (a fresh clone whose compiles this machine's cache has):
    // the assembly says which are its own, and they are put there from those the machine keeps (KeptLowerings).
    // Where they aren't kept, the scripts are compiled again, once for each in a session.
    [InitializeOnLoad]
    static class PurrCSharp
    {
        internal const string Folder = "Library/Purr/csharp";

        // The analyzer lowers PlayerSpawner on every install. Its code belongs in a build,
        // but only a scene or prefab using it is evidence that the project needs one.
        internal const string BuiltInComponents = "PurrNet.Cheetah.Components";
        internal static bool HasProjectCode
        {
            get
            {
                var folder = Path.Combine(PurrSettings.ProjectFolder, Folder);
                return Directory.Exists(folder) && Directory.EnumerateFiles(folder, "*.purr")
                    .Any(file => Path.GetFileName(file) != BuiltInComponents + ".purr");
            }
        }
        const string AskedKey = "PurrNet.Cheetah.CSharpCompiledAgainFor";
        const string NamesKey = "PurrNet.Cheetah.GameAssemblies";
        const string DirsKey = "PurrNet.Cheetah.GameAssemblyDirs";
        const string CachedKey = "PurrNet.Cheetah.GameAssembliesCached";

        static PurrCSharp()
        {
            if (PurrSettings.OnlyReads) return;
            // CompilationPipeline.GetAssemblies() is ~110-250 ms on every domain reload:
            // cache the game assembly names and asmdef folders in SessionState until an .asmdef, .asmref or csc.rsp
            // changes (PurrChanges.InvalidateAssemblies).
            // The csc.rsp generic attributes need is written inside the compile, by the one that knows the compiler
            // (compiler/csharp/Analyzer/LanguageVersionFile.cs), so nothing here writes one.
            // As the scripts load, so a batch run (a build server's, a test run) compiles again before its work
            Check();
            CompilationPipeline.compilationFinished += _ => EditorApplication.delayCall += Check;
        }

        internal static void Invalidate()
        {
            SessionState.EraseBool(CachedKey);
            SessionState.EraseString(NamesKey);
            SessionState.EraseString(DirsKey);
        }

        // The project's assemblies that reference PurrNet.Cheetah.Api, the package's own aside, cached in SessionState
        static void GetGameAssemblies(out string[] names, out string[] dirs)
        {
            if (SessionState.GetBool(CachedKey, false))
            {
                var rawNames = SessionState.GetString(NamesKey, "");
                var rawDirs = SessionState.GetString(DirsKey, "");
                names = rawNames.Length == 0 ? System.Array.Empty<string>() : rawNames.Split('\n');
                dirs = rawDirs.Length == 0 ? System.Array.Empty<string>() : rawDirs.Split('\n');
                return;
            }
            var project = PurrSettings.ProjectFolder;
            var assets = Path.Combine(project, "Assets");
#pragma warning disable CS0618 // Unity 6000.0 has no other
            var game = CompilationPipeline.GetAssemblies()
#pragma warning restore CS0618
                .Where(a => !PackageAssemblies.Contains(a.name) && a.assemblyReferences.Any(r => r.name == "PurrNet.Cheetah.Api"))
                .ToArray();
            var nameSet = new SortedSet<string>(System.StringComparer.Ordinal);
            var dirSet = new SortedSet<string>(System.StringComparer.OrdinalIgnoreCase);
            if (Directory.Exists(assets)) dirSet.Add(assets);
            foreach (var assembly in game)
            {
                nameSet.Add(assembly.name);
#pragma warning disable CS0618 // Unity 6000.0 has no other
                var asmdef = CompilationPipeline.GetAssemblyDefinitionFilePathFromAssemblyName(assembly.name);
#pragma warning restore CS0618
                if (string.IsNullOrEmpty(asmdef)) continue;
                var full = Path.GetFullPath(Path.Combine(project, asmdef));
                if (!full.StartsWith(assets, System.StringComparison.OrdinalIgnoreCase)) continue;
                var dir = Path.GetDirectoryName(full);
                if (!string.IsNullOrEmpty(dir)) dirSet.Add(dir);
            }
            names = nameSet.ToArray();
            dirs = dirSet.ToArray();
            SessionState.SetString(NamesKey, string.Join("\n", names));
            SessionState.SetString(DirsKey, string.Join("\n", dirs));
            SessionState.SetBool(CachedKey, true);
        }

        // The package's assemblies and the generated package's, which hold no game code: the analyzer skips them by
        // these names (PurrAnalyzer.PackageAssemblies), and a game's own assembly may be named
        // PurrNet.Cheetah.Anything else
        internal static readonly string[] PackageAssemblies =
        {
            "PurrNet.Cheetah.Api", "PurrNet.Cheetah.Game", "PurrNet.Cheetah.Runtime", "PurrNet.Cheetah.Runtime.CSharp",
            "PurrNet.Cheetah.Runtime.URP", "PurrNet.Cheetah.Editor", "PurrNet.Cheetah.Editor.Android", "PurrNet.Cheetah.Editor.iOS",
            "Unity.PurrNet.Cheetah.CodeGen",
        };

        // Unity's own assemblies of the scripts outside an .asmdef's folder: each references PurrNet.Cheetah.Api,
        // which is auto-referenced, wherever it has a script, and is gone with its last one
        static readonly string[] Predefined =
        {
            "Assembly-CSharp", "Assembly-CSharp-firstpass", "Assembly-CSharp-Editor", "Assembly-CSharp-Editor-firstpass",
        };

        // What the lowering writes of an assembly, by the ends of its files' names (PurrAnalyzer)
        internal const string PurrEnd = ".purr", MapEnd = ".purr.map", NoneEnd = ".none"; // (none: it has no simulated code)
        static readonly string[] Lowered = { PurrEnd, MapEnd, ".purr.hints", NoneEnd, ".identities.json", Lowering.KeyEnd };

        // The game's Purr is that of the assemblies Unity has now: before each build, while nothing compiles. A few files
        // looked at
        internal static void Settle()
        {
            if (EditorApplication.isCompiling) return;
            RemoveGone();
            Check();
        }

        // What an assembly that's gone left in Library/Purr/csharp
        // (its scripts moved into an .asmdef's folder, so Assembly-CSharp has none and isn't compiled) is no compile's
        // to write again, and would build its classes a second time, from files that moved: an assembly is gone where
        // its DLL is (Library/ScriptAssemblies), and one of an .asmdef that no longer references PurrNet.Cheetah.Api
        // is no game assembly (GetGameAssemblies, read again as an .asmdef changes).
        internal static void RemoveGone()
        {
            var project = PurrSettings.ProjectFolder;
            var folder = Path.Combine(project, Folder);
            if (!Directory.Exists(folder)) return;
            string[] files;
            try { files = Directory.GetFiles(folder); }
            catch (IOException) { return; }
            GetGameAssemblies(out var names, out _);
            var scripts = Path.Combine(project, "Library", "ScriptAssemblies");
            var kept = new Dictionary<string, bool>(System.StringComparer.Ordinal);
            foreach (var file in files)
            {
                var name = AssemblyOf(Path.GetFileName(file));
                if (name == null) continue;
                if (!kept.TryGetValue(name, out var keep))
                {
                    keep = File.Exists(Path.Combine(scripts, name + ".dll"))
                           && (System.Array.IndexOf(Predefined, name) >= 0 || System.Array.IndexOf(names, name) >= 0);
                    kept[name] = keep;
                }
                if (keep) continue;
                try { File.Delete(file); }
                catch (IOException) { }
                catch (System.UnauthorizedAccessException) { }
            }
        }

        static string AssemblyOf(string file)
        {
            string name = null;
            foreach (var end in Lowered)
            {
                // The longest end that fits: Game.purr.map is Game's, not Game.purr's
                if (file.Length > end.Length && file.EndsWith(end, System.StringComparison.Ordinal)
                    && (name == null || file.Length - end.Length < name.Length))
                    name = file.Substring(0, file.Length - end.Length);
            }
            return name;
        }

        // Library/Purr/csharp made what the assemblies Unity has were lowered to, and the scripts compiled again where
        // nothing keeps what one of them was, or it is of a script that's gone: once for each lowering in a session, and
        // never under a match, nor where the scripts have errors, whose assemblies are those of before them
        internal static void Check()
        {
            var lacking = TakeKept();
            if (lacking.Length == 0 || EditorApplication.isCompiling || EditorUtility.scriptCompilationFailed || EditorApplication.isPlayingOrWillChangePlaymode) return;
            var asked = SessionState.GetString(AskedKey, "").Split('\n');
            if (lacking.All(asked.Contains)) return;
            SessionState.SetString(AskedKey, string.Join("\n", asked.Union(lacking)));
            CompilationPipeline.RequestScriptCompilation(RequestScriptCompilationOptions.CleanBuildCache);
        }

        // The assemblies whose lowering isn't in Library/Purr/csharp and is kept nowhere, or is there and of a script that's
        // gone, each with its key. While a match plays on those files (PurrLiveHold) they are left as they are, and so is
        // what a compile going on writes
        internal static string[] TakeKept()
        {
            if (PurrSettings.OnlyReads || PurrLiveHold.On || Compiling) return System.Array.Empty<string>();
            GetGameAssemblies(out var names, out _);
            var lacking = new List<string>();
            foreach (var name in names)
            {
                var at = Path.Combine(PurrSettings.ProjectFolder, Folder, name);
                var key = AssemblyKey.Of(Path.Combine(PurrSettings.ProjectFolder, "Library", "ScriptAssemblies", name + ".dll"));
                // One that names none was compiled with no generator of ours: what is there is all there is to go by
                var own = key != null && Lowering.KeyOf(at) == key;
                var kept = key == null || own ? null : KeptLowerings.Get(name, key);
                if (kept != null)
                {
                    if (!kept.Write(at, key)) continue; // purr is reading one of them: written the next time this looks
                    TakeUses(name, key);
                    own = true;
                }
                var there = own || (key == null && (File.Exists(at + PurrEnd) || File.Exists(at + NoneEnd)));
                if (!there || (own && AnyGone(ScriptsOf(at, key)))) lacking.Add(name + "|" + key);
            }
            return lacking.ToArray();
        }

        // Unity 7 can give an assembly that still has a script removed just as a compile with it ended, where its cache
        // has none of the scripts without it: no other compile comes, and the game would have the script until the next
        // change to any. A script Unity knows is gone, then: one whose removal it hasn't seen has a compile coming
        internal static bool AnyGone(string[] scripts) => scripts.Any(script => !AssetDatabase.AssetPathExists(script));

        // The project's scripts that the lowering at `at` is of, by its line map
        internal static string[] ScriptsOf(string at, string key)
        {
            if (scriptsOf.TryGetValue(at + "|" + key, out var known)) return known;
            var scripts = new HashSet<string>(System.StringComparer.Ordinal);
            try
            {
                if (!File.Exists(at + MapEnd)) return System.Array.Empty<string>();
                foreach (var line in File.ReadLines(at + MapEnd))
                {
                    var from = line.IndexOf('\t') + 1;
                    if (from > 0 && string.CompareOrdinal(line, from, "Assets/", 0, "Assets/".Length) == 0) scripts.Add(line.Substring(from, line.IndexOf('\t', from) - from));
                }
            }
            catch (IOException)
            {
                return System.Array.Empty<string>();
            }
            return scriptsOf[at + "|" + key] = scripts.ToArray();
        }

        static readonly Dictionary<string, string[]> scriptsOf = new();

        // Unity's compile of the scripts is going on, between its two events (PurrBuild)
        internal static bool Compiling;

        // ...and what the post-processor went by of the [Local] fields as it wove that assembly (PurrLocalUses)
        static void TakeUses(string assembly, string key)
        {
            var kept = Path.Combine(KeptLowerings.Of(assembly, key), assembly + PurrLocalUses.RecordEnd);
            KeptLowerings.Write(Path.Combine(PurrSettings.ProjectFolder, "Library", "Purr", "woven", assembly + PurrLocalUses.RecordEnd),
                                File.Exists(kept) ? File.ReadAllBytes(kept) : null);
        }

    }
}
