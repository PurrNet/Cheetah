// A Unity project as its own compile last saw it: the folder (the one above a script with both Assets and
// ProjectSettings), and each assembly the editor compiles (EditorBuild). Reading Unity's compile rather than the
// project's .asmdef files and Unity's rules for them means the porter compiles each script exactly as Unity does,
// packages, plugins and Unity's own symbols included.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace PurrNet.Cheetah.CSharp.PortTool
{
    // A script chosen: its compile (none where Unity's lists it in none), its path as that compile names it, and
    // whether it was named by itself
    sealed class Chosen
    {
        public Compile Compile;
        public string Path;
        public string Full;
        public bool Named;
    }

    sealed class UnityProject
    {
        public string Root;          // Whole, with '/' and no '/' at its end
        public EditorBuild Build;

        static readonly StringComparer PathComparer = OperatingSystem.IsWindows() ? StringComparer.OrdinalIgnoreCase : StringComparer.Ordinal;

        // The scripts in a folder and the folders in it, but those Unity leaves out (hidden, or named with a '~' at
        // the end), in the order of their paths
        public static IEnumerable<string> ScriptsIn(string folder)
        {
            var found = new List<string>();
            void Walk(string at)
            {
                foreach (var file in Directory.GetFiles(at, "*.cs"))
                {
                    if (!System.IO.Path.GetFileName(file).StartsWith(".", StringComparison.Ordinal))
                        found.Add(file);
                }
                foreach (var dir in Directory.GetDirectories(at))
                {
                    string name = System.IO.Path.GetFileName(dir);
                    if (!name.StartsWith(".", StringComparison.Ordinal) && !name.EndsWith("~", StringComparison.Ordinal))
                        Walk(dir);
                }
            }
            Walk(folder);
            found.Sort(StringComparer.Ordinal);
            return found;
        }

        public static UnityProject Open(string project, string first)
        {
            string root = project ?? Above(first);
            if (root == null)
                throw new Refused(Program.Failed, $"{first} isn't in a Unity project. No folder above it has both Assets and ProjectSettings.");
            if (!Directory.Exists(System.IO.Path.Combine(root, "Assets")))
                throw new Refused(Program.Failed, $"{root} isn't a Unity project. It has no Assets folder.");
            root = root.Replace('\\', '/').TrimEnd('/');
            var build = EditorBuild.Last(root)
                ?? throw new Refused(Program.Failed, $"{root} has no editor build in Library/Bee or Library/MSBuild. Open the project in Unity once, then port again.");
            return new UnityProject { Root = root, Build = build };
        }

        // The folder above `path` with both Assets and ProjectSettings in it
        static string Above(string path)
        {
            for (var dir = System.IO.Path.GetDirectoryName(path); !string.IsNullOrEmpty(dir); dir = System.IO.Path.GetDirectoryName(dir))
            {
                if (Directory.Exists(System.IO.Path.Combine(dir, "Assets")) && Directory.Exists(System.IO.Path.Combine(dir, "ProjectSettings")))
                    return dir;
            }
            return null;
        }

        public string Full(string path) => ProjectPaths.Full(Root, path);

        // Each script with its compile. One named that no compile lists is refused (Unity hasn't compiled it yet); one
        // found in a folder is left alone, and said so
        public List<Chosen> Choose(List<(string path, bool named)> scripts)
        {
            var listed = new Dictionary<string, (Compile compile, string source)>(PathComparer);
            foreach (var compile in Build.Compiles)
            {
                foreach (var source in compile.Sources)
                    listed.TryAdd(Full(source), (compile, source));
            }
            var chosen = new List<Chosen>();
            var seen = new HashSet<string>(PathComparer);
            foreach (var (path, named) in scripts)
            {
                string full = System.IO.Path.GetFullPath(path);
                if (!seen.Add(full))
                {
                    // Named and in a folder named too: named
                    if (named)
                        chosen.First(c => PathComparer.Equals(c.Full, full)).Named = true;
                    continue;
                }
                if (listed.TryGetValue(full, out var found))
                {
                    chosen.Add(new Chosen { Compile = found.compile, Path = found.source, Full = full, Named = named });
                    continue;
                }
                string shown = ProjectPaths.Shown(Root, full);
                if (named)
                    throw new Refused(Program.Failed, $"{shown} isn't in any assembly Unity compiled ({Build.Record}). Let Unity compile and fix any compile errors, then port it.");
                chosen.Add(new Chosen { Path = shown, Full = full, Named = false });
            }
            return chosen;
        }
    }
}
