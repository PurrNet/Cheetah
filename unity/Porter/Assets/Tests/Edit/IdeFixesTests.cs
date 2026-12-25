// The quick fixes in the IDE (PurrIdeFixes): the projects Unity's IDE packages write name the package's fixes DLL
// beside its analyzer, and Unity's own compile never sees it. No IDE is run here: each package's own generator writes
// the project files, as it does when its IDE asks, and the test reads what they name. (That the shipped DLL loads as an
// IDE loads it and fixes what the shipped analyzer says is the C# front end's `fixes` test.)

using System;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEditor.Compilation;

namespace Porter.EditorTests
{
    public class IdeFixesTests
    {
        const string Analyzer = "PurrNet.Cheetah.CSharp.Analyzer.dll";
        const string Fixes = "PurrNet.Cheetah.CSharp.CodeFixes.dll";

        // The package's own function, which its editor assembly keeps to itself (PurrIdeFixes is internal)
        static string WithFixes(string content) =>
            (string)typeof(PurrPort).Assembly.GetType("PurrNet.Cheetah.Editor.PurrIdeFixes", true)
                .GetMethod("WithFixes", BindingFlags.Static | BindingFlags.NonPublic).Invoke(null, new object[] { content });

        static string Project(string line, string analyzer) =>
            "<Project ToolsVersion=\"4.0\">" + line + "  <ItemGroup>" + line + "    <Compile Include=\"Assets\\Game\\Walker.cs\" />" + line + "  </ItemGroup>" + line +
            "  <ItemGroup>" + line + (analyzer != null ? "    <Analyzer Include=\"" + analyzer + "\" />" + line : "") +
            "    <Analyzer Include=\"C:\\Tools\\Other.Analyzers.dll\" />" + line + "  </ItemGroup>" + line + "</Project>" + line;

        [Test]
        public void TheFixesAreNamedOnTheLineAfterTheAnalyzer()
        {
            foreach (var line in new[] { "\r\n", "\n" })
            {
                foreach (var folder in new[] { @"C:\Game &amp; Co\Library\PackageCache\dev.purrnet.cheetah\Runtime\Api\Analyzer", "/home/dev/purr/unity/dev.purrnet.cheetah/Runtime/Api/Analyzer" })
                {
                    var separator = folder.Contains("\\") ? "\\" : "/";
                    var project = Project(line, folder + separator + Analyzer);
                    var named = WithFixes(project);
                    var item = "    <Analyzer Include=\"" + folder + separator + "IDE~" + separator + Fixes + "\" />" + line;
                    StringAssert.Contains(Analyzer + "\" />" + line + item, named, "the fixes follow the analyzer, in its folder's IDE~, its path written as the analyzer's is");
                    Assert.AreEqual(project, named.Replace(item, ""), "nothing else of the project is changed, and its line ends are kept");
                    Assert.AreEqual(named, WithFixes(named), "a project that names the fixes is left as it is");
                }
            }
            var plain = Project("\r\n", null);
            Assert.AreEqual(plain, WithFixes(plain), "a project that doesn't run the analyzer is left alone");
        }

        // The .NET the porter runs on, in each layout an editor has had: in its contents, or in their Resources/Scripting
        // (macOS from 6000.3)
        [TestCase("NetCoreRuntime")]
        [TestCase("DotNetSdk")]
        [TestCase("Resources/Scripting/NetCoreRuntime")]
        [TestCase("Resources/Scripting/DotNetSdk")]
        public void UnitysDotnetIsFoundInEachLayout(string folder)
        {
            var find = typeof(PurrPort).GetMethod("DotnetIn", BindingFlags.Static | BindingFlags.NonPublic);
            var contents = Path.Combine(Path.GetTempPath(), "purr-contents-" + Guid.NewGuid().ToString("N"));
            try
            {
                Directory.CreateDirectory(Path.Combine(contents, folder));
                Assert.IsNull(find.Invoke(null, new object[] { contents, "dotnet" }), "a folder without the program isn't taken");
                var program = Path.Combine(contents, folder, "dotnet");
                File.WriteAllText(program, "");
                var found = (string)find.Invoke(null, new object[] { contents, "dotnet" });
                Assert.IsNotNull(found, "the program is found in " + folder);
                Assert.AreEqual(Path.GetFullPath(program), Path.GetFullPath(found));
            }
            finally
            {
                Directory.Delete(contents, true);
            }
        }

        // Unity's compile is handed the analyzer and not the fixes, which a '~' folder keeps from Unity
        [Test]
        public void UnitysCompileIsHandedTheAnalyzerAlone()
        {
            var game = CompilationPipeline.GetAssemblies(AssembliesType.Editor).Single(a => a.name == "Porter.Game");
            var analyzers = game.compilerOptions.RoslynAnalyzerDllPaths;
            Assert.IsTrue(analyzers.Any(p => p.EndsWith(Analyzer, StringComparison.OrdinalIgnoreCase)), "the game's compile runs the analyzer: " + string.Join(", ", analyzers));
            Assert.IsFalse(analyzers.Any(p => p.IndexOf("CodeFixes", StringComparison.OrdinalIgnoreCase) >= 0), "and nothing of the fixes: " + string.Join(", ", analyzers));
#if UNITY_MSBUILD_ENABLED
            var given = Directory.GetFiles(Path.Combine(PurrSettings.ProjectFolder, "Library", "MSBuild", "ProjectData"), "Editor*.json");
#else
            var given = Directory.GetFiles(Path.Combine(PurrSettings.ProjectFolder, "Library", "Bee", "artifacts"), "Porter.Game.rsp", SearchOption.AllDirectories);
#endif
            Assert.IsNotEmpty(given, "Unity compiled the game");
            foreach (var file in given)
                StringAssert.DoesNotContain("CodeFixes", File.ReadAllText(file), file);
            Assert.IsTrue(File.Exists(ShippedFixes), "the package ships the fixes: " + ShippedFixes);
        }

        static string ShippedFixes
        {
            get
            {
                var package = UnityEditor.PackageManager.PackageInfo.FindForAssembly(typeof(PurrPort).Assembly);
                return Path.Combine(package.resolvedPath, "Runtime", "Api", "Analyzer", "IDE~", Fixes);
            }
        }

        // A class of an IDE's package, in the package's editor assembly
        static Type Find(string name) =>
            Type.GetType(name + ", " + (name.StartsWith("Packages.Rider.", StringComparison.Ordinal) ? "Unity.Rider.Editor" : "Unity.VisualStudio.Editor"), false)
            ?? throw new AssertionException($"no {name}: the project's manifest has com.unity.ide.rider and com.unity.ide.visualstudio");

        static string GameProject => Path.Combine(PurrSettings.ProjectFolder, "Porter.Game.csproj");

        // The project of the game's assembly as a generator wrote it (the file taken away before, so it is this
        // generator's): it names the analyzer, then the fixes, which are there on disk
        static void ReadsTheFixes(string who)
        {
            var path = GameProject;
            FileAssert.Exists(path, who + " wrote the game's project");
            var text = File.ReadAllText(path);
            var items = Regex.Matches(text, "<Analyzer Include=\"([^\"]+)\"").Cast<Match>().Select(m => m.Groups[1].Value.Replace("&amp;", "&")).ToList();
            var analyzer = items.FindIndex(i => i.EndsWith(Analyzer, StringComparison.OrdinalIgnoreCase));
            Assert.GreaterOrEqual(analyzer, 0, who + "'s project runs the analyzer: " + string.Join(", ", items));
            Assert.Less(analyzer + 1, items.Count, who + "'s project names nothing after the analyzer");
            var fixes = items[analyzer + 1];
            StringAssert.EndsWith(Fixes, fixes, who + "'s project names the fixes after the analyzer");
            var full = Path.IsPathRooted(fixes) ? fixes : Path.Combine(PurrSettings.ProjectFolder, fixes);
            FileAssert.Exists(full, who + "'s project names the fixes where they are");
            Assert.AreEqual(Path.GetFullPath(ShippedFixes), Path.GetFullPath(full), who + "'s project names the package's fixes");
        }

        // Rider's package writes each project with every analyzer Unity's compile runs. Through 3.0 it has one
        // generator; 3.1 (7000.0's) has an abstract one and two under it, SDK-style projects (from Unity 6000.7) and the
        // older kind, and each is run
        [Test]
        public void RidersProjectsNameTheFixes()
        {
            var generator = Find("Packages.Rider.Editor.ProjectGeneration.ProjectGeneration");
            var kinds = generator.IsAbstract
                ? new[] { "SdkStyleProjectGeneration", "LegacyStyleProjectGeneration" }.Select(k => Find("Packages.Rider.Editor.ProjectGeneration." + k)).ToArray()
                : new[] { generator };
            foreach (var kind in kinds)
            {
                File.Delete(GameProject);
                var made = Activator.CreateInstance(kind, true);
                kind.GetMethod("Sync", BindingFlags.Instance | BindingFlags.Public, null, Type.EmptyTypes, null).Invoke(made, null);
                ReadsTheFixes(generator.IsAbstract ? "Rider's " + kind.Name : "Rider");
            }
        }

        // Visual Studio's package writes analyzers for an installation that takes them: one is handed to its generator
        // (Visual Studio 2022's for its own projects, VS Code's for the SDK-style ones it writes for VS Code), and the
        // generator writes the projects as for that IDE
        static void VisualStudios(string generatorType, string installationType, Version version)
        {
            var generator = Activator.CreateInstance(Find(generatorType), true);
            var installation = Activator.CreateInstance(Find(installationType), true);
            installationType = installation.GetType().Name;
            installation.GetType().GetProperty("Path").SetValue(installation, Path.Combine(PurrSettings.ProjectFolder, "Temp", "NoIde", installationType));
            installation.GetType().GetProperty("Version").SetValue(installation, version);
            installation.GetType().GetProperty("Name").SetValue(installation, installationType);
            var field = Find("Microsoft.Unity.VisualStudio.Editor.ProjectGeneration").GetField("m_CurrentInstallation", BindingFlags.Instance | BindingFlags.NonPublic);
            Assert.IsNotNull(field, "Visual Studio's generator keeps the installation it writes for");
            field.SetValue(generator, installation);
            File.Delete(GameProject);
            generator.GetType().GetMethod("GenerateAndWriteSolutionAndProjects", BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic, null, Type.EmptyTypes, null)
                .Invoke(generator, null);
        }

        [Test]
        public void VisualStudiosProjectsNameTheFixes()
        {
            if (UnityEngine.Application.platform != UnityEngine.RuntimePlatform.WindowsEditor)
                Assert.Ignore("Visual Studio's package has its Windows installation only in a Windows editor");
            VisualStudios("Microsoft.Unity.VisualStudio.Editor.LegacyStyleProjectGeneration", "Microsoft.Unity.VisualStudio.Editor.VisualStudioForWindowsInstallation", new Version(17, 0));
            ReadsTheFixes("Visual Studio");
        }

        [Test]
        public void VSCodesProjectsNameTheFixes()
        {
            VisualStudios("Microsoft.Unity.VisualStudio.Editor.SdkStyleProjectGeneration", "Microsoft.Unity.VisualStudio.Editor.VisualStudioCodeInstallation", new Version(1, 90));
            StringAssert.Contains("Sdk=", File.ReadAllText(GameProject), "the SDK-style project VS Code reads");
            ReadsTheFixes("VS Code");
        }
    }
}
