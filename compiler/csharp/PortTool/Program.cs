// purr-port: the porter (compiler/csharp/Porter) as a program, which `purr port` and Unity's "Make Simulated" window
// run.
//
//   purr-port [--project <folder>] [--write] [--json] <script or folder>...
//       Ports the scripts named and those in the folders named, as Unity's compile of the project last compiled them
//       (EditorBuild): with no flag it writes nothing, and says each file's changes as a diff, what
//       was done and why, and what is left; --write writes them, each file only where it is still as it was read;
//       --json says it all as JSON (Unity's window), each file's bytes after it and a digest of them before.
//   purr-port --apply <a file --json wrote> [--json]
//       Writes what that run showed, each file only where it is still as it was then.
//
// Exit codes: 0 nothing to do (or, for --apply, all written), 1 failed (or a file not written as it changed on disk),
// 2 usage, 3 ported clean (nothing left), 4 ported with something left for the developer.
//
// Roslyn is the project's own: the compiler Unity's compile ran (EditorBuild.Roslyn) is beside the
// assemblies this loads, so nothing here brings a compiler of its own or needs one installed (--roslyn names another
// folder of Roslyn's assemblies). Nothing here touches a type of Roslyn's until that folder is known (Roslyn.Use).

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.CompilerServices;

namespace PurrNet.Cheetah.CSharp.PortTool
{
    static class Program
    {
        internal const int NothingToDo = 0, Failed = 1, Usage = 2, PortedClean = 3, PortedWithLeft = 4;

        const string UsageText =
            "usage: purr port [--write] [--json] <script or folder>...\n" +
            "       purr port --apply <file purr port --json wrote> [--json]";

        static int Main(string[] args)
        {
            Console.OutputEncoding = new System.Text.UTF8Encoding(false);
            try
            {
                return Run(args);
            }
            catch (Refused e)
            {
                Console.Error.WriteLine("purr: " + e.Message);
                return e.Code;
            }
        }

        static int Run(string[] args)
        {
            bool write = false, json = false;
            string apply = null, project = null, roslyn = null;
            var paths = new List<string>();
            for (int i = 0; i < args.Length; i++)
            {
                string arg = args[i];
                if (arg == "--write") write = true;
                else if (arg == "--json") json = true;
                else if (arg == "--apply" && i + 1 < args.Length) apply = args[++i];
                else if (arg == "--project" && i + 1 < args.Length) project = args[++i];
                else if (arg == "--roslyn" && i + 1 < args.Length) roslyn = args[++i];
                else if (arg == "--help" || arg == "-h")
                {
                    Console.WriteLine(UsageText);
                    return NothingToDo;
                }
                else if (arg.StartsWith("-", StringComparison.Ordinal))
                    throw new Refused(Usage, $"port doesn't take '{arg}'\n{UsageText}");
                else paths.Add(arg);
            }
            if (apply != null)
            {
                if (paths.Count > 0 || write)
                    throw new Refused(Usage, $"port --apply takes only the file a --json run wrote\n{UsageText}");
                return Applied.Run(apply, json);
            }
            if (paths.Count == 0)
                throw new Refused(Usage, $"port needs the scripts or folders to make simulated\n{UsageText}");

            // The scripts, each by its whole path: a file named is chosen by name, a folder's are found
            var named = new List<(string path, bool named)>();
            foreach (var path in paths)
            {
                string full = Path.GetFullPath(path);
                if (File.Exists(full))
                {
                    if (!full.EndsWith(".cs", StringComparison.OrdinalIgnoreCase))
                        throw new Refused(Failed, $"{path} isn't a C# script. Pass .cs files or folders.");
                    named.Add((full, true));
                }
                else if (Directory.Exists(full))
                {
                    int before = named.Count;
                    foreach (var file in UnityProject.ScriptsIn(full))
                        named.Add((file, false));
                    if (named.Count == before)
                        throw new Refused(Failed, $"{path} has no C# scripts");
                }
                else
                    throw new Refused(Failed, $"no file or folder {path}");
            }
            var unity = UnityProject.Open(project != null ? Path.GetFullPath(project) : null, named[0].path);
            var chosen = unity.Choose(named);
            string compiler = roslyn != null ? Path.GetFullPath(roslyn) : unity.Build.Roslyn;
            if (compiler == null || !File.Exists(Path.Combine(compiler, "Microsoft.CodeAnalysis.CSharp.dll")))
                throw new Refused(Failed, compiler == null
                    ? $"Unity's last build ({unity.Build.Record}) names no C# compiler. Let Unity compile the project again, or pass a folder of Roslyn's assemblies with --roslyn."
                    : $"{compiler} has no Microsoft.CodeAnalysis.CSharp.dll. Pass a folder that does with --roslyn, like a .NET SDK's sdk/<version>/Roslyn/bincore.");
            Roslyn.Use(compiler);
            return Port(unity, chosen, write, json);
        }

        // Kept out of Run, so that nothing of Roslyn's is loaded before Roslyn.Use says where it is
        [MethodImpl(MethodImplOptions.NoInlining)]
        static int Port(UnityProject unity, List<Chosen> chosen, bool write, bool json) => Ported.Run(unity, chosen, write, json);
    }

    // What the program refuses to do, said in a line, with its exit code
    sealed class Refused : Exception
    {
        public Refused(int code, string message) : base(message) => Code = code;
        public int Code { get; }
    }

    // Roslyn's assemblies, loaded from the folder of the compiler Unity's compile ran as .NET asks for them
    static class Roslyn
    {
        public static void Use(string folder)
        {
            System.Runtime.Loader.AssemblyLoadContext.Default.Resolving += (context, name) =>
            {
                string path = Path.Combine(folder, name.Name + ".dll");
                return File.Exists(path) ? context.LoadFromAssemblyPath(path) : null;
            };
        }
    }
}
