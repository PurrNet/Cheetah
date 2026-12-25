// The C# purr writes of the game's types (Packages/dev.purrnet.cheetah.generated) that stops compiling while the
// editor is open, as after an upgrade of the package or of purr: Unity loads no script then, and the package's editor
// as it was loaded has purr write the folder again, which Unity compiles, and the scripts load
// (PurrGenerated).

using System.Collections;
using System.Collections.Generic;
using System.IO;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEngine;
using UnityEngine.TestTools;

namespace Identities.EditorTests
{
    public class GeneratedTests
    {
        const string Words = "// Packages/dev.purrnet.cheetah.generated is purr's";
        // What an older purr's C# names that a newer package took away
        const string Stale = "[global::PurrNet.Cheetah.Unity.PurrMesh] sealed class StaleByAnUpgrade : global::System.Attribute { }\n";

        static string Generated => Path.Combine(PurrSettings.ProjectFolder, "Packages", "dev.purrnet.cheetah.generated", "PurrGame.cs");
        // The file as purr wrote it, kept where the load of the scripts leaves it (a test's own values are lost there)
        static string Kept => Path.Combine(PurrSettings.ProjectFolder, "Library", "Identities.GeneratedTests.kept");

        [UnityTest, Timeout(900000)]
        public IEnumerator AGeneratedFileThatStopsCompilingIsWrittenAgainAndTheScriptsLoad()
        {
            Assert.IsTrue(PurrBuild.Now(), "the game builds first");
            var was = File.ReadAllText(Generated);
            StringAssert.StartsWith(Words, was, "each C# file purr writes there says first that the folder is purr's");
            StringAssert.Contains("purr unity Assets -o Library/Purr --assets Assets", was, "...and what writes it again");
            File.WriteAllText(Kept, was);
            var at = was.IndexOf("\nnamespace ", System.StringComparison.Ordinal) + 1;
            Assert.Greater(at, 0, "the file has a namespace");
            File.WriteAllText(Generated, was.Insert(at, Stale));
            StringAssert.Contains(Stale, File.ReadAllText(Generated));
            LogAssert.ignoreFailingMessages = true; // Unity's compile says its errors
            // What the package's editor says of the folder meanwhile: nothing, where purr mends it
            var said = new List<string>();
            Application.LogCallback hear = (text, _, _) =>
            {
                if (text.StartsWith("purr: ", System.StringComparison.Ordinal) && text.Contains("doesn't compile")) said.Add(text);
            };
            Application.logMessageReceived += hear;
            try
            {
                yield return null;
                AssetDatabase.Refresh();
                Assert.IsTrue(EditorApplication.isCompiling, "Unity compiles the file");
                // The test runner holds the compile with the scripts' load: let both go while Unity compiles, as the
                // runner's RecompileScripts does, and hold them again once it has failed, as a load would end the test
                EditorApplication.UnlockReloadAssemblies();
                while (EditorApplication.isCompiling) yield return null;
                EditorApplication.LockReloadAssemblies();
                Assert.IsTrue(EditorUtility.scriptCompilationFailed, "the generated C# doesn't compile");
                Assert.IsTrue(PurrGenerated.Fails, "...which the package's editor, as it was loaded, saw");

                // With nothing asked: purr writes the folder again, and Unity compiles it
                var until = EditorApplication.timeSinceStartup + 600;
                while (!HintTests.Compiling && EditorApplication.timeSinceStartup < until) yield return null;
                Assert.IsTrue(HintTests.Compiling, "purr wrote the folder again and Unity compiles it, within 600 seconds: " + PurrBuild.Describe());
                // The scripts' load is still held here, as Play or another tool holds it: the folder compiles (from
                // Unity's build cache, which no assemblyCompilationFinished says), and the package's editor, which
                // looks once a second, knows it and says nothing of a purr that doesn't fit
                var looked = EditorApplication.timeSinceStartup + 60;
                while (PurrGenerated.Fails && EditorApplication.timeSinceStartup < looked) yield return null;
                Assert.IsFalse(PurrGenerated.Fails, "the package's editor knows the folder compiles while the scripts' load is held, within 60 seconds: " +
                               (EditorApplication.isCompiling ? "Unity says it still compiles" : EditorUtility.scriptCompilationFailed ? "Unity says its compile failed" : "Unity's compile failed nowhere"));
                CollectionAssert.IsEmpty(said, "...and said nothing of the folder as purr mended it");
            }
            finally
            {
                Application.logMessageReceived -= hear;
            }
            // ...and the scripts load
            yield return new WaitForDomainReload();

            LogAssert.ignoreFailingMessages = false;
            Assert.IsFalse(EditorUtility.scriptCompilationFailed, "the project compiles");
            Assert.AreEqual(File.ReadAllText(Kept), File.ReadAllText(Generated), "purr wrote the file as it was before");
            Assert.IsFalse(PurrGenerated.Fails, "...as the package's editor knows, where Unity took the folder's compile from its cache");
        }

        // A test that failed leaves the file as purr wrote it, compiled and loaded before the next test
        [UnityTearDown]
        public IEnumerator AsItWas()
        {
            LogAssert.ignoreFailingMessages = false;
            if (!File.Exists(Kept)) yield break;
            var kept = File.ReadAllText(Kept);
            File.Delete(Kept);
            if (File.ReadAllText(Generated) == kept && !EditorUtility.scriptCompilationFailed) yield break;
            File.WriteAllText(Generated, kept);
            AssetDatabase.Refresh();
            yield return null;
            if (HintTests.Compiling) yield return new WaitForDomainReload();
        }
    }
}
