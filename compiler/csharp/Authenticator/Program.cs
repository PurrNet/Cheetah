// purr-auth: the program beside a dedicated server that checks who its players are, for a game whose authenticator is
// C# (Unity's, Godot's). A dedicated server has no .NET in it, so this is the game's compiled code on a .NET of its own.
//
//   purr-auth <folder> <assembly> <class>
//       Answers the server (platform/src/authenticator.h) with the MatchAuthenticator <class> in <folder>/<assembly>.dll.
//   purr-auth --publish <server> --assembly <a.dll> [--class <class>] [--from <folder>]... [--linux <purr>]
//       Puts all it needs beside the built server: <server>.auth/ with this program, the .NET it's running on, the
//       game's assemblies the class reaches and the native libraries they call (from <a.dll>'s folder and each --from),
//       and <server>.authenticator, which names it. With no --class it's the one <a.dll> names,
//       [assembly: Settings(authenticator = typeof(...))]; one that names none has an older build's taken away. Says
//       what the check reaches of the engine first, each a line a compiler would write, and then publishes nothing and
//       ends with 1. With --linux the server is Linux's (x86_64): built elsewhere, its .NET is the Linux build of the one
//       this runs on, which `purr runtime` (the purr named) fetches once a machine.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Runtime.Loader;
using System.Text;
using System.Text.Json.Nodes;

namespace PurrNet.Cheetah.CSharp.Authenticator
{
    static class Program
    {
        static int Main(string[] args)
        {
            try
            {
                if (args.Length == 3 && !args[0].StartsWith("--", StringComparison.Ordinal)) return Serve(args[0], args[1], args[2]);
                if (args.Length > 2 && args[0] == "--publish") return Publish(args);
                Console.Error.WriteLine("purr-auth: give it <folder> <assembly> <class>, or --publish <server> --assembly <a.dll> [--class <class>] [--from <folder>]... [--linux <purr>]");
                return 2;
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is BadImageFormatException || e is System.ComponentModel.Win32Exception)
            {
                Console.Error.WriteLine("purr-auth: error: " + e.Message);
                return 1;
            }
        }

        // ---- Beside the server ----

        static int Serve(string folder, string assembly, string name)
        {
            folder = Path.GetFullPath(folder);
            AssemblyLoadContext.Default.Resolving += (context, wanted) =>
            {
                var path = Path.Combine(folder, wanted.Name + ".dll");
                return File.Exists(path) ? context.LoadFromAssemblyPath(path) : null;
            };
            var type = AssemblyLoadContext.Default.LoadFromAssemblyPath(Path.Combine(folder, assembly + ".dll")).GetType(name, false);
            if (type == null)
            {
                Console.Error.WriteLine($"purr-auth: {assembly}.dll has no class {name}. Build the server again");
                return 2;
            }
            object authenticator;
            try
            {
                authenticator = Activator.CreateInstance(type, true);
            }
            catch (Exception e) when (e is TargetInvocationException || e is MissingMethodException)
            {
                Console.Error.WriteLine($"purr-auth: can't create {name}, so no one can join: {e.InnerException ?? e}");
                return 2;
            }
            // The game's own copy of the package has the rest, in the version the game was compiled with
            var package = type;
            while (package != null && package.FullName != "PurrNet.Cheetah.MatchAuthenticator") package = package.BaseType;
            var run = package?.Assembly.GetType("PurrNet.Cheetah.AuthenticatorProgram")?.GetMethod("Run");
            if (run != null) return (int)run.Invoke(null, new[] { authenticator });
            Console.Error.WriteLine($"purr-auth: {name} isn't a PurrNet.Cheetah.MatchAuthenticator. Build the server again");
            return 2;
        }

        // ---- Putting it there ----

        static int Publish(string[] args)
        {
            string server = args[1], name = null, assembly = null, purr = null;
            var from = new List<string>();
            var known = args.Length % 2 == 0;
            for (var i = 2; i + 1 < args.Length; i += 2)
            {
                if (args[i] == "--class") name = args[i + 1];
                else if (args[i] == "--assembly") assembly = args[i + 1];
                else if (args[i] == "--from") from.Add(args[i + 1]);
                else if (args[i] == "--linux") purr = args[i + 1];
                else known = false;
            }
            if (!known || assembly == null)
            {
                Console.Error.WriteLine("purr-auth: --publish <server> --assembly <a.dll> [--class <class>] [--from <folder>]... [--linux <purr>]");
                return 2;
            }
            server = Path.GetFullPath(server);
            var stem = server.EndsWith(".exe", StringComparison.OrdinalIgnoreCase) ? server.Substring(0, server.Length - 4) : server;
            var folder = stem + ".auth";
            var named = stem + ".authenticator";
            File.Delete(named); // A server started meanwhile lets no one in, rather than asking half a program
            assembly = Path.GetFullPath(assembly);
            from.Insert(0, Path.GetDirectoryName(assembly));
            if (name == null)
            {
                string other;
                (name, other) = Named.In(assembly);
                if (name == null)
                {
                    if (Directory.Exists(folder)) Directory.Delete(folder, true);
                    return 0;
                }
                if (other != null) assembly = Path.Combine(from[0], other + ".dll");
            }
            var linux = purr != null || RuntimeInformation.IsOSPlatform(OSPlatform.Linux);
            var reached = new Reached(from, linux ? "linux" : RuntimeInformation.IsOSPlatform(OSPlatform.Windows) ? "win" : "osx",
                purr != null ? "x64" : RuntimeInformation.OSArchitecture.ToString().ToLowerInvariant());
            var problems = reached.From(assembly, name);
            foreach (var problem in problems) Console.Error.WriteLine(problem);
            if (problems.Count > 0) return 1;
            var runtime = purr != null && !(RuntimeInformation.IsOSPlatform(OSPlatform.Linux) && RuntimeInformation.OSArchitecture == Architecture.X64)
                ? LinuxRuntime(purr) : OwnRuntime();

            if (Directory.Exists(folder)) Directory.Delete(folder, true);
            var game = Path.Combine(folder, "game");
            Directory.CreateDirectory(game);
            foreach (var path in reached.Assemblies.Concat(reached.Natives)) File.Copy(path, Path.Combine(game, Path.GetFileName(path)), true);
            var own = typeof(Program).Assembly.Location;
            File.Copy(own, Path.Combine(folder, "purr-auth.dll"), true);
            var config = JsonNode.Parse(File.ReadAllText(Path.ChangeExtension(own, ".runtimeconfig.json")));
            // .NET ends at its start on a Linux with no ICU, and a server's often has none: a culture asked for by its name
            // is the invariant one there
            if (linux) config["runtimeOptions"]["configProperties"] = new JsonObject
            {
                ["System.Globalization.Invariant"] = true,
                ["System.Globalization.PredefinedCulturesOnly"] = false,
            };
            File.WriteAllText(Path.Combine(folder, "purr-auth.runtimeconfig.json"), config.ToJsonString() + "\n", new UTF8Encoding(false));
            var dotnet = CopyRuntime(runtime, folder);
            var there = Path.GetFileName(folder);
            File.WriteAllText(named, string.Join("\n", $"./{there}/{dotnet}", "exec", $"{there}/purr-auth.dll", $"{there}/game",
                Path.GetFileNameWithoutExtension(assembly), name) + "\n", new UTF8Encoding(false));
            return 0;
        }

        // A .NET's framework of one version, in the folder that has its program: <root>/shared/Microsoft.NETCore.App/<version>
        static string OwnRuntime()
        {
            var framework = RuntimeEnvironment.GetRuntimeDirectory().TrimEnd('/', '\\');
            var root = Path.GetFullPath(Path.Combine(framework, "..", "..", ".."));
            var dotnet = RuntimeInformation.IsOSPlatform(OSPlatform.Windows) ? "dotnet.exe" : "dotnet";
            if (!File.Exists(Path.Combine(root, dotnet))) // A distribution's, whose framework is elsewhere than its program
                throw new IOException($"{dotnet} is missing from the .NET in {root}. Install .NET from https://dot.net and set DOTNET_ROOT to its folder");
            return framework;
        }

        static string LinuxRuntime(string purr)
        {
            var version = Path.GetFileName(OwnRuntime());
            var start = new ProcessStartInfo(purr, $"runtime dotnet {version}") { UseShellExecute = false, CreateNoWindow = true,
                RedirectStandardOutput = true, RedirectStandardError = true, StandardOutputEncoding = Encoding.UTF8, StandardErrorEncoding = Encoding.UTF8 };
            using var process = Process.Start(start);
            var error = process.StandardError.ReadToEndAsync();
            var root = process.StandardOutput.ReadToEnd().Trim();
            process.WaitForExit();
            if (process.ExitCode != 0 || root.Length == 0)
                throw new IOException($"couldn't get .NET {version} for Linux, which the server's join check needs: {error.Result.Trim()}");
            return Path.Combine(root, "shared", "Microsoft.NETCore.App", version);
        }

        // That .NET less what only a debugger reads: dotnet, its host and the framework
        static string CopyRuntime(string framework, string folder)
        {
            var root = Path.GetFullPath(Path.Combine(framework, "..", "..", ".."));
            var dotnet = File.Exists(Path.Combine(root, "dotnet.exe")) ? "dotnet.exe" : "dotnet";
            File.Copy(Path.Combine(root, dotnet), Path.Combine(folder, dotnet), true); // With its permission to run
            var host = Directory.GetDirectories(Path.Combine(root, "host", "fxr")).OrderBy(VersionOf).Last();
            CopyFolder(host, Path.Combine(folder, "host", "fxr", Path.GetFileName(host)));
            CopyFolder(framework, Path.Combine(folder, "shared", "Microsoft.NETCore.App", Path.GetFileName(framework)));
            foreach (var licence in new[] { "LICENSE.txt", "LICENSE.TXT", "ThirdPartyNotices.txt" })
                if (File.Exists(Path.Combine(root, licence))) File.Copy(Path.Combine(root, licence), Path.Combine(folder, licence), true);
            return dotnet;
        }

        static Version VersionOf(string folder)
        {
            return Version.TryParse(Path.GetFileName(folder).Split('-')[0], out var version) ? version : new Version(0, 0);
        }

        static void CopyFolder(string from, string to)
        {
            Directory.CreateDirectory(to);
            foreach (var path in Directory.GetFiles(from))
            {
                var name = Path.GetFileName(path);
                if (name.StartsWith("mscordaccore", StringComparison.Ordinal) || name.StartsWith("mscordbi", StringComparison.Ordinal)
                    || name.StartsWith("libmscordaccore", StringComparison.Ordinal) || name.StartsWith("libmscordbi", StringComparison.Ordinal)
                    || name.StartsWith("Microsoft.DiaSymReader", StringComparison.Ordinal) || name.EndsWith(".pdb", StringComparison.Ordinal)) continue;
                File.Copy(path, Path.Combine(to, name), true);
            }
        }
    }
}
