// Generic attributes ([On<Events.Spawned>], [Before<Player>], [With<Owner>]) are C# 11. Unity compiles a project's
// scripts as C# 9 (`-langversion:9.0`, in 6000.7 too) and then reads a csc.rsp: Assets/csc.rsp, which Unity applies to
// every assembly, packages' included, and the one beside an .asmdef for that assembly. So the game's assemblies need
// one naming a C# with generic attributes, and which one depends on the compiler the editor ships:
//  - Unity 6000.0 to 6000.4 (Roslyn 4.3.1, whose latest C# is 10) have them only as a preview feature: `preview`.
//  - Unity 6000.5 on (the .NET SDK's Roslyn) have released C# 11: `11`, by its name. Never `preview` there: it is a later
//    C# that compiles other code differently, in every package too (6000.7's preview, C# 14, binds an array's
//    `Reverse()` to the span one, which returns void: CS0023 in Unity's Test Framework). Nor `latest`, for the same reason.
// A project that has this generator's `preview` from an older editor is moved to `11` once its compiler has released it.
// The package's editor code can't write it first: Unity loads no script assembly till every one compiles, so a project
// whose scripts use them from their first compile stops there (batch mode ends with "Scripts have compiler errors", the
// editor opens in Safe Mode), and so does a new .asmdef's first compile. This runs inside that compile: it writes the
// assembly's csc.rsp, and Unity, seeing it changed as the compile ends, compiles again with it in the same refresh. It
// alone writes it, as it alone knows the compiler. A generator, and not the analyzer: the compiler runs its generators
// before it reads a declaration, and ends its analyzers as it finds these very errors, so the analyzer wrote the file or
// didn't by how busy the machine was.

using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;

namespace PurrNet.Cheetah.CSharp
{
    [Generator(LanguageNames.CSharp)]
    public sealed class LanguageVersionFile : IIncrementalGenerator
    {
        // A `-langversion:` option in a response file, its value captured
        static readonly Regex Option = new Regex(@"(?<=^|\s)[-/]langversion:(\S+)", RegexOptions.IgnoreCase | RegexOptions.Multiline);

        /// <summary>Whether this compiler has released C# 11 (its latest C# is 11 or later), so it takes `-langversion:11`.</summary>
        internal static bool CompilerReleasedCSharp11 => (int)LanguageVersion.Latest.MapSpecifiedToEffectiveVersion() >= 1100;

        /// <summary>The option that gives a compiler generic attributes: C# 11 by name where released, else preview.</summary>
        internal static string LineFor(bool released11) => released11 ? "-langversion:11" : "-langversion:preview";

        /// <summary>
        /// A response file with the option added, or null when it already names a language version: that one is the
        /// project's choice and stays.
        /// </summary>
        internal static string WithLine(string text, bool released11)
        {
            if (Option.IsMatch(text)) return null;
            var sep = text.Length == 0 || text.EndsWith("\n", StringComparison.Ordinal) ? "" : "\n";
            return text + sep + LineFor(released11) + "\n";
        }

        /// <summary>
        /// A response file whose `-langversion:preview` is `-langversion:11`, or null when it names no preview. Only where
        /// the compiler has released C# 11: there `preview` is a later C#, never what generic attributes needed.
        /// </summary>
        internal static string Upgraded(string text)
        {
            var changed = false;
            var next = Option.Replace(text, match =>
            {
                if (!string.Equals(match.Groups[1].Value, "preview", StringComparison.OrdinalIgnoreCase)) return match.Value;
                changed = true;
                return match.Value.Substring(0, match.Value.Length - match.Groups[1].Value.Length) + "11";
            });
            return changed ? next : null;
        }

        // Unity's own assemblies, of the scripts outside any .asmdef's folder, which Assets/csc.rsp is for
        static readonly string[] Predefined =
        {
            "Assembly-CSharp", "Assembly-CSharp-firstpass", "Assembly-CSharp-Editor", "Assembly-CSharp-Editor-firstpass",
        };

        public void Initialize(IncrementalGeneratorInitializationContext context)
        {
            var compiles = context.CompilationProvider.Combine(context.AdditionalTextsProvider.Collect());
            context.RegisterSourceOutput(compiles, static (_, compile) =>
            {
                var (compilation, files) = compile;
                // Unity's compile alone names the project, and an IDE's, at each key typed, ends here
                var project = UnityCompile.ProjectFolder(files);
                if (project != null && GameCode.MayHold(compilation) && Lowerer.DetectHost(compilation) == SimulationHost.Unity)
                    Ensure(compilation, project);
            });
        }

        // `project` is Unity's project folder (Unity's compile alone names it): nothing outside its Assets is written
        static void Ensure(Compilation compilation, string project)
        {
            var tree = compilation.SyntaxTrees.FirstOrDefault();
            if (!(tree?.Options is CSharpParseOptions parse)) return;
            var released = CompilerReleasedCSharp11;
            var preview = parse.LanguageVersion == LanguageVersion.Preview;
            // C# 11 or later by name: generic attributes compile, nothing to write
            if (!preview && (int)parse.LanguageVersion >= 1100) return;
            // Preview, and this compiler has no released C# 11: preview is what it needs
            if (preview && !released) return;
            var assets = Path.GetFullPath(Path.Combine(project, "Assets"));
            var folder = Array.IndexOf(Predefined, compilation.AssemblyName) >= 0 ? assets : AsmdefFolder(compilation, assets);
            if (preview)
            {
                // A newer editor opening a project an older one gave `preview`: that file, and Assets/csc.rsp, which
                // every assembly reads, move to 11
                Rewrite(Path.Combine(assets, "csc.rsp"), Upgraded);
                if (folder != null && !string.Equals(folder, assets, StringComparison.OrdinalIgnoreCase))
                    Rewrite(Path.Combine(folder, "csc.rsp"), Upgraded);
                return;
            }
            if (folder == null) return;
            Rewrite(Path.Combine(folder, "csc.rsp"), text => WithLine(text, released), create: true);
        }

        // Writes the file as `change` makes it; `change` answers null to leave it as it is
        static void Rewrite(string rsp, Func<string, string> change, bool create = false)
        {
            try
            {
                if (!create && !File.Exists(rsp)) return;
                var next = change(File.Exists(rsp) ? File.ReadAllText(rsp) : "");
                if (next != null) File.WriteAllText(rsp, next, new UTF8Encoding(false));
            }
            catch (IOException)
            {
                // Another of Unity's compiles writing the same file (Assembly-CSharp's and Assembly-CSharp-Editor's)
            }
            catch (UnauthorizedAccessException)
            {
            }
        }

        // The folder of the assembly's .asmdef, under Assets: the nearest folder above one of its scripts that holds
        // one (a script under an .asmref's folder is another assembly's folder, and says nothing of where it is)
        static string AsmdefFolder(Compilation compilation, string assets)
        {
            foreach (var tree in compilation.SyntaxTrees)
            {
                if (string.IsNullOrEmpty(tree.FilePath)) continue;
                string dir;
                try
                {
                    // Unity names its scripts from the project's folder (Assets/Game/Player.cs), and the compiler's
                    // server runs in a folder of its own
                    dir = Path.GetDirectoryName(Path.GetFullPath(Path.Combine(Path.GetDirectoryName(assets), tree.FilePath)));
                }
                catch (ArgumentException)
                {
                    continue;
                }
                for (; dir != null && Under(dir, assets); dir = Path.GetDirectoryName(dir))
                {
                    try
                    {
                        if (!Directory.Exists(dir)) continue;
                        if (Directory.EnumerateFiles(dir, "*.asmdef").Any()) return dir;
                        if (Directory.EnumerateFiles(dir, "*.asmref").Any()) break;
                    }
                    catch (IOException)
                    {
                        break;
                    }
                    catch (UnauthorizedAccessException)
                    {
                        break;
                    }
                }
            }
            return null;
        }

        static bool Under(string dir, string assets) =>
            dir.Length > assets.Length && dir.StartsWith(assets, StringComparison.OrdinalIgnoreCase)
            && (dir[assets.Length] == Path.DirectorySeparatorChar || dir[assets.Length] == Path.AltDirectorySeparatorChar);
    }
}
