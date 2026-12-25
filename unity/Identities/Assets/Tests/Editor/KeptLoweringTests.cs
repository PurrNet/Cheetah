using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Kept;
using UnityEditor;
using UnityEngine.TestTools;

namespace Identities.EditorTests
{
    // The game's Purr is written as Unity compiles its C#, and Unity keeps assemblies it has compiled on the machine:
    // scripts as they were before are given theirs from there, with no compiler run and so nothing lowered. The files the
    // game is built from are those of the assemblies Unity has all the same.
    public class KeptLoweringTests
    {
        const string Game = "Identities.Game";

        static string InProject(string path) => Path.Combine(PurrSettings.ProjectFolder, path);
        static string Lowered(string end) => InProject(PurrCSharp.Folder + "/" + Game + end);
        static string Purr => File.ReadAllText(Lowered(".purr"));
        static string Key(string assembly) => AssemblyKey.Of(InProject("Library/ScriptAssemblies/" + assembly + ".dll"));
        static Dictionary<string, byte[]> Files => Directory.GetFiles(InProject(PurrCSharp.Folder), Game + ".*").ToDictionary(file => file, File.ReadAllBytes);

        [Test]
        public void EachAssemblyNamesTheLoweringThatIsThere()
        {
            foreach (var assembly in new[] { Game, "Identities.EditorTests", PurrCSharp.BuiltInComponents })
            {
                var key = Key(assembly);
                Assert.IsNotNull(key, assembly + " names its lowering");
                Assert.AreEqual(key, Lowering.KeyOf(InProject(PurrCSharp.Folder + "/" + assembly)), assembly + "'s is there");
                Assert.IsNotNull(KeptLowerings.Get(assembly, key), assembly + "'s is kept");
            }
            Assert.IsNull(Key("PurrNet.Cheetah.Runtime"), "the package's own assembly has none");
        }

        // The files of another compile, and a Library made anew: what Unity gives an assembly of with nothing lowered
        [Test]
        public void AnotherCompilesFilesAreMadeTheAssemblysOwn()
        {
            var own = Files;
            Assert.AreEqual(5, own.Count, "the Purr, its map, its hints, its facts, and which it is: " + string.Join(", ", own.Keys));
            try
            {
                File.WriteAllText(Lowered(".purr"), "component Another { }\n");
                File.WriteAllText(Lowered(Lowering.KeyEnd), new string('0', KeptLowerings.KeyLength));
                Settled(own);
                foreach (var file in own.Keys) File.Delete(file);
                Settled(own);
            }
            finally
            {
                foreach (var file in own) File.WriteAllBytes(file.Key, file.Value);
            }
        }

        static void Settled(Dictionary<string, byte[]> own)
        {
            CollectionAssert.IsEmpty(PurrCSharp.TakeKept(), "no script has to be compiled again");
            var now = Files;
            CollectionAssert.AreEquivalent(own.Keys, now.Keys);
            foreach (var file in own) CollectionAssert.AreEqual(file.Value, now[file.Key], file.Key);
        }

        [Test]
        public void OneThatIsKeptNowhereIsCompiledAgain()
        {
            const string Named = "PURR_LOWERED";
            var own = Files;
            var before = Environment.GetEnvironmentVariable(Named);
            Environment.SetEnvironmentVariable(Named, InProject("Temp/no lowering is kept here"));
            try
            {
                CollectionAssert.IsEmpty(PurrCSharp.TakeKept(), "with its files there, nothing is asked for");
                File.Delete(Lowered(Lowering.KeyEnd));
                CollectionAssert.AreEqual(new[] { Game + "|" + Key(Game) }, PurrCSharp.TakeKept());
            }
            finally
            {
                Environment.SetEnvironmentVariable(Named, before);
                foreach (var file in own) File.WriteAllBytes(file.Key, file.Value);
            }
        }

        // What Unity 7 can give as a script is removed (PurrCSharp.AnyGone)
        [Test]
        public void AnAssemblyOfAScriptThatIsGoneIsNoticed()
        {
            var scripts = PurrCSharp.ScriptsOf(Lowered(""), Key(Game));
            CollectionAssert.Contains(scripts, Edited);
            CollectionAssert.AllItemsAreUnique(scripts);
            Assert.IsFalse(PurrCSharp.AnyGone(scripts), "each is there");
            Assert.IsTrue(PurrCSharp.AnyGone(scripts.Append("Assets/Game/Gone.cs").ToArray()));
        }

        const string Added = "Assets/Game/Passing.cs";
        const string AddedText = "using PurrNet.Cheetah;\n\nnamespace Identities\n{\n    public class Passing : SimulatedIdentity\n    {\n        public int seen;\n\n" +
                                 "        [Simulate]\n        void Count()\n        {\n            seen += 1;\n        }\n    }\n}\n";

        // ...and with another changed as it goes, so Unity has no compile of the scripts as they then are
        [UnityTest, Timeout(900000)]
        public IEnumerator AScriptTakenAwayIsGoneFromTheGame()
        {
            SessionState.SetString(Before, File.ReadAllText(Script));
            File.WriteAllText(InProject(Added), AddedText + "// " + Guid.NewGuid() + "\n");
            AssetDatabase.Refresh();
            yield return new WaitForDomainReload();
            Assert.IsTrue(PurrBuild.Now(), "the game builds");
            StringAssert.Contains("Passing", Purr);
            yield return null;
            if (HintTests.Compiling) yield return new WaitForDomainReload(); // The component purr wrote of it
            File.WriteAllText(Script, SessionState.GetString(Before, "") + "// " + Guid.NewGuid() + "\n");
            AssetDatabase.DeleteAsset(Added);
            AssetDatabase.Refresh();
            yield return new WaitForDomainReload();
            if (HintTests.Compiling) yield return new WaitForDomainReload();
            Assert.IsTrue(PurrBuild.Now(), "the game builds");
            StringAssert.DoesNotContain("Passing", Purr);
            File.WriteAllText(Script, SessionState.GetString(Before, ""));
            AssetDatabase.Refresh();
            yield return new WaitForDomainReload();
            if (HintTests.Compiling) yield return new WaitForDomainReload();
            Assert.IsTrue(PurrBuild.Now(), "the game builds");
        }

        const string Edited = "Assets/Game/Health.cs", From = "if (value < 100) value += 1;", To = "if (value < 102) value += 1;";
        static string Script => InProject(Edited);
        const string Before = "KeptLoweringTests.Before", Round = "KeptLoweringTests.Round";

        // Unity 7 has each of the two from the second time on
        [UnityTest, Timeout(900000)]
        public IEnumerator AnEditPutBackAndMadeAgainIsLoweredEachTime()
        {
            StringAssert.Contains(From, File.ReadAllText(Script));
            Assert.IsTrue(PurrBuild.Now(), "the game builds");
            SessionState.SetString(Before, Purr);
            for (var round = 0; round < 4; round++)
            {
                SessionState.SetInt(Round, round);
                var text = File.ReadAllText(Script);
                File.WriteAllText(Script, round % 2 == 0 ? text.Replace(From, To) : text.Replace(To, From));
                AssetDatabase.Refresh();
                yield return new WaitForDomainReload();
                round = SessionState.GetInt(Round, 0);
                Assert.IsTrue(PurrBuild.Now(), "the game builds");
                if (round % 2 == 0) Assert.AreNotEqual(SessionState.GetString(Before, ""), Purr, $"the line changed is in the game's Purr (round {round})");
                else Assert.AreEqual(SessionState.GetString(Before, ""), Purr, $"the line put back is in the game's Purr (round {round})");
            }
        }
    }
}
