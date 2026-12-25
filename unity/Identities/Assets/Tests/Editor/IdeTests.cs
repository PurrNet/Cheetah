// The IDE's half of the thread hints (PurrIde): the projects Unity writes for an IDE are handed the schedule of the
// game's last build as an additional file, which the analyzer holds its hints to there. No IDE is run here, and no
// IDE package writes a project: these hold what the package does when one calls it, and the file it keeps.
// (The analyzer handed the file is the C# front end's own test, purr_csharp's `analyzer-hints`.)

using System.IO;
using System.Linq;
using System.Reflection;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEngine;
using UnityEngine.TestTools;

namespace Identities.EditorTests
{
    public class IdeTests
    {
        const string Item = "<AdditionalFiles Include=\"";

        static string ProjectText(string line, bool analyzer)
        {
            return "<?xml version=\"1.0\" encoding=\"utf-8\"?>" + line + "<Project ToolsVersion=\"4.0\" DefaultTargets=\"Build\">" + line +
                   "  <ItemGroup>" + line + "    <Compile Include=\"Assets\\Game\\Link.cs\" />" + line +
                   (analyzer ? "    <Analyzer Include=\"C:\\Game\\Library\\PackageCache\\dev.purrnet.cheetah\\Runtime\\Api\\Analyzer\\PurrNet.Cheetah.CSharp.Analyzer.dll\" />" + line : "") +
                   "  </ItemGroup>" + line + "</Project>" + line;
        }

        [Test]
        public void AProjectThatRunsTheAnalyzerIsHandedTheSchedulesFileOnce()
        {
            const string file = @"C:\Game & Co\Library\Purr\ide\PurrNet.Cheetah.schedule.txt";
            foreach (var line in new[] { "\r\n", "\n" })
            {
                var project = ProjectText(line, true);
                var handed = PurrIde.Handed(project, file);
                var item = "  <ItemGroup>" + line + "    " + Item + @"C:\Game &amp; Co\Library\Purr\ide\PurrNet.Cheetah.schedule.txt" + "\" />" + line + "  </ItemGroup>" + line;
                StringAssert.Contains(item + "</Project>", handed, "the file is an additional file of the project, its path as XML has it");
                Assert.AreEqual(project, handed.Replace(item, ""), "nothing else of the project is changed, and its line ends are kept");
                Assert.AreSame(handed, PurrIde.Handed(handed, file), "a project that names the file is left as it is");
            }
            var plain = ProjectText("\r\n", false);
            Assert.AreSame(plain, PurrIde.Handed(plain, file), "a project that doesn't run the analyzer is left alone");
            Assert.AreEqual(PurrIde.FileName, Path.GetFileName(PurrIde.SchedulePath));
            StringAssert.EndsWith("Library/Purr/ide/" + PurrIde.FileName, PurrIde.SchedulePath.Replace('\\', '/'));
        }

        // Unity's IDE packages find the method by its name on every AssetPostprocessor, and call it with a project's
        // path and text: the shape they look for is the one the package has
        [Test]
        public void TheIdePackagesFindTheMethodTheyCall()
        {
            var types = TypeCache.GetTypesDerivedFrom<AssetPostprocessor>().Where(t => t == typeof(PurrIde)).ToArray();
            Assert.AreEqual(1, types.Length);
            var method = types[0].GetMethod("OnGeneratedCSProject", BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic);
            Assert.IsNotNull(method);
            Assert.AreEqual(typeof(string), method.ReturnType);
            CollectionAssert.AreEqual(new[] { typeof(string), typeof(string) }, method.GetParameters().Select(p => p.ParameterType).ToArray());
            // Called as they call it: the project comes back with the file, and the file is there
            var written = (string)method.Invoke(null, new object[] { "Identities.Game.csproj", ProjectText("\r\n", true) });
            StringAssert.Contains(Item + System.Security.SecurityElement.Escape(PurrIde.SchedulePath) + "\"", written);
            FileAssert.Exists(PurrIde.SchedulePath);
        }

        [Test, Timeout(900000)]
        public void TheFileFollowsEachBuildThatBuiltAndStaysThroughOneThatFailed()
        {
            var builds = Path.Combine(PurrSettings.ProjectFolder, "Library/Purr/schedule.json");
            Assert.IsTrue(PurrBuild.Now(), "the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            var built = File.ReadAllText(PurrIde.SchedulePath);
            StringAssert.Contains("Identities.Link_Drift\ton one thread: it changes Transform, ", built, "the IDEs' file has the build's systems, and what keeps each on one thread");
            var read = PurrScheduleFile.Read();
            Assert.AreEqual(read.systems.Count(system => system.kind != "(a view)") + read.untested.Length, built.Split('\n').Length - 1);
            // ...and where a reference is used that nothing tested, by the file as the project has it (PCS0938)
            StringAssert.IsMatch(@"(?m)^untested\tAssets/Game/\w+\.cs\t\w+\t\d+\t\d+\t\d+\t[^\t]*\t.+ may have no .+ here\.", built);

            // The game changes: the file follows. (One more system over what the game has, and then a declaration
            // that can't be read: neither changes the game's generated C#, so Unity has nothing to compile after
            // this test, which the tests that enter Play need.)
            var purr = Path.Combine(PurrSettings.ProjectFolder, "Assets/Game/Idle.purr");
            const string system = "system Idles(mut Identities.Raft raft)\n{\n    raft.drift = raft.drift * 1.0;\n}\n";
            try
            {
                File.WriteAllText(purr, system);
                Assert.IsTrue(PurrBuild.Now(), "the game builds with one more system: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
                var changed = File.ReadAllText(PurrIde.SchedulePath);
                StringAssert.Contains("Idles", changed);
                FileAssert.Exists(builds);

                // A build that fails leaves no schedule, and the IDEs' file as the last build that built wrote it
                File.WriteAllText(purr, system + "\nsingleton Idle { nope n; }\n");
                LogAssert.Expect(LogType.Error, new Regex(@"^purr: Assets/Game/Idle\.purr:6:\d+: error: .*nope"));
                Assert.IsFalse(PurrBuild.Now(), "a game with an error doesn't build");
                FileAssert.DoesNotExist(builds);
                Assert.AreEqual(changed, File.ReadAllText(PurrIde.SchedulePath));
            }
            finally
            {
                File.Delete(purr);
                File.Delete(purr + ".meta");
            }
            Assert.IsTrue(PurrBuild.Now(), "the game builds as it was: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            Assert.AreEqual(built, File.ReadAllText(PurrIde.SchedulePath));
            Assert.IsFalse(EditorApplication.isCompiling, "none of this changed the game's generated C#");
        }

        [Test]
        public void ProjectsWrittenBeforeTheFileWasHandedAreToldApart()
        {
            var folder = Path.Combine(PurrSettings.ProjectFolder, "Temp", "PurrIdeTests");
            if (Directory.Exists(folder)) Directory.Delete(folder, true);
            Directory.CreateDirectory(folder);
            try
            {
                Assert.IsFalse(PurrIde.Stale(folder), "no project, nothing to write again");
                File.WriteAllText(Path.Combine(folder, "A.csproj"), ProjectText("\r\n", false));
                Assert.IsFalse(PurrIde.Stale(folder), "a project that doesn't run the analyzer says nothing");
                File.WriteAllText(Path.Combine(folder, "B.csproj"), ProjectText("\r\n", true));
                Assert.IsTrue(PurrIde.Stale(folder), "one that runs it and isn't handed the file was written before");
                File.WriteAllText(Path.Combine(folder, "B.csproj"), PurrIde.Handed(ProjectText("\r\n", true), PurrIde.SchedulePath));
                Assert.IsFalse(PurrIde.Stale(folder));
            }
            finally
            {
                Directory.Delete(folder, true);
            }
        }
    }
}
