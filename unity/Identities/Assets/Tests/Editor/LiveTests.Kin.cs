// Classes under classes changed while the game plays,
// in the Barracks scene (Assets/Game/Soldier.cs, Medic.cs, Sergeant.cs): an override added
// to a class under another goes into the match with no script loaded, as any simulated code does; a class added under
// another waits for Play's end, said so, and the next Play goes on with the match it was stopped in, the new class in
// its game. The machinery is LiveTests.cs's.

using System.Collections;
using System.IO;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;
using Session = PurrNet.Cheetah.Session;

namespace Identities.EditorTests
{
    public partial class LiveTests
    {
        const string Barracks = "Assets/Scenes/Barracks.unity";
        const string MedicScript = "Assets/Game/Medic.cs";
        const string Heals = "        public override void Hit(int by)";
        const string ShotsKey = "Identities.LiveTests.Shots"; // The sergeant's shots as the first Play was stopped
        const string MedicKey = "Identities.LiveTests.Medic"; // The Medic's script as the project has it
        // A class under the Soldier, in a script of its own: a class is one to a file, as Unity saves one script class
        // for a file (PCS0526 refuses another in Medic.cs)
        const string Veteran = "Assets/Game/Veteran.cs";
        const string VeteranText =
            "using PurrNet.Cheetah;\n\nnamespace Identities\n{\n    // Added while the game played (LiveTests.Kin.cs)\n" +
            "    public class Veteran : Soldier\n    {\n        public int medals;\n\n        [Simulate]\n" +
            "        protected override void Drill()\n        {\n            base.Drill();\n            medals += 1;\n        }\n    }\n}\n";

        Medic medic;
        Sergeant sergeant;

        // Play in the Barracks scene, with the match at its first second
        IEnumerator PlayBarracks()
        {
            Build("as the project is");
            EditorSceneManager.OpenScene(Barracks, OpenSceneMode.Single);
            EditorSettings.enterPlayModeOptionsEnabled = true;
            EditorSettings.enterPlayModeOptions = EnterPlayModeOptions.DisableDomainReload | EnterPlayModeOptions.DisableSceneReload;
            yield return new EnterPlayMode();
            Session.Start();
            Assert.IsTrue(Application.isPlaying, "the editor entered Play");
            medic = null;
            sergeant = null;
            // The Medic the sergeant hits, by its name: the Reserve is a Medic too, and nothing hits it
            yield return Until(() => (runner = PurrRunner.current) != null && (medic = GameObject.Find("Medic")?.GetComponent<Medic>()) != null
                                     && (sergeant = Object.FindAnyObjectByType<Sergeant>()) != null && sergeant.shots > 30, 60, "the barracks' match to play its first second");
        }

        // The Medic's hits as they come, each with what it took: (hits, lost) at the frame each was first seen
        IEnumerator Hits(int count, System.Collections.Generic.List<int> taken)
        {
            var hits = medic.hits;
            var lost = medic.lost;
            var shots = sergeant.shots;
            while (taken.Count < count)
            {
                yield return Until(() => medic.hits != hits || sergeant.shots < shots, 30, "the sergeant to hit the Medic");
                Assert.GreaterOrEqual(sergeant.shots, shots, "the match played on");
                Assert.AreEqual(hits + 1, medic.hits, "one hit a frame: they come ten ticks apart");
                taken.Add(medic.lost - lost);
                hits = medic.hits;
                lost = medic.lost;
                shots = sergeant.shots;
            }
        }

        [UnityTest, Timeout(900000)]
        public IEnumerator AnOverrideAndAClassUnderAnotherAddedWhilePlaying()
        {
            NeedsRecompileAfterPlay();
            // Unity loads the scripts again after each Play, and the method goes on from where it was with every local
            // and field new: the Medic's script as it was is kept where that leaves it
            var written = Original(MedicScript);
            StringAssert.Contains(Heals, written);
            SessionState.SetString(MedicKey, written);
            PurrResume.Forget();
            PurrSettings.instance.resumePlay = true;
            var first = InPlay(Added(written));
            while (first != null && first.MoveNext()) yield return first.Current;
            // Unity compiled the Medic's override and the Veteran as Play ended, and loaded them; the generated C# of the
            // package's own build since then may wait already (Ended)
            if (HintTests.Compiling) yield return new WaitForDomainReload();
            if (SessionState.GetString(FailedKey, "").Length == 0 && SessionState.GetBool(DoneKey, false))
            {
                // The game built with the Veteran has other generated C#, the class's component among it, which Unity
                // compiles and loads at its next chance: here, and not as the next Play starts, where the load of
                // the scripts would take the test's place in its steps with it. (Unity's test runner lets the scripts
                // load in a test only while it yields WaitForDomainReload.)
                Build("with the Veteran");
                yield return null;
                if (HintTests.Compiling) yield return new WaitForDomainReload();
                Assert.IsFalse(Application.isPlaying, "Play ended");
                Assert.IsTrue(PurrResume.HasSaved, PurrResume.LastSavedSaid);
                PurrSettings.instance.resumePlay = true;
                var second = InPlay(AddedAndResumed());
                while (second != null && second.MoveNext()) yield return second.Current;
                // ...and, put back before that Play ended, compiles and loads the project's own again, and the
                // generated C# of the game without the Veteran after it
                yield return null;
                if (HintTests.Compiling) yield return new WaitForDomainReload();
                Build("with the Veteran gone");
                yield return null;
                if (HintTests.Compiling) yield return new WaitForDomainReload();
            }
            PurrSettings.instance.resumePlay = false;
            PurrResume.Forget();
            SessionState.EraseString(MedicKey);
            SessionState.EraseInt(ShotsKey);
            if (!Application.isPlaying) EditorSceneManager.OpenScene(Scene, OpenSceneMode.Single);
            Ended();
        }

        IEnumerator Added(string written)
        {
            yield return PlayBarracks();
            var loaded = typeof(Medic).Assembly;
            unityCompiled = false;

            // As built: each hit of five takes four of the Medic (its Hit takes one off, and a Soldier has no armor)
            var taken = new System.Collections.Generic.List<int>();
            yield return Hits(2, taken);
            CollectionAssert.AreEqual(new[] { 4, 4 }, taken, "each hit took four");

            // 1. An override added to the class under another: the Medic's own armor of three. Code alone, which goes
            // in with no script loaded: the next hits take one
            var compiles = PurrLive.Compiles;
            Write(MedicScript, written.Replace(Heals, "        protected override int Armor() => 3;\n\n" + Heals));
            yield return Until(() => PurrLive.Compiles > compiles, Limit, "Unity's compiler to have been run for the Medic's override");
            Assert.IsFalse(PurrLive.HasErrors, string.Join("\n", PurrLive.Errors.Select(e => e.text)));
            Assert.IsEmpty(PurrLive.Waiting, "an override of a method no class marks is code alone, and waits for nothing");
            yield return Until(() => runner.buildsTaken == 1, Limit, "the match to take in the build with the override");
            yield return Until(() => !PurrBuild.Building, Limit, "the build to have ended");
            Assert.AreEqual(0, runner.buildsStartedOver, "the match goes on");
            taken.Clear();
            yield return Hits(2, taken);
            Assert.AreEqual(1, taken[1], "a hit after the override went in took one: the Medic's own Armor ran, through the Soldier's Hit");
            Assert.IsFalse(unityCompiled, "Unity compiled nothing meanwhile");
            Assert.AreSame(loaded, typeof(Medic).Assembly, "and loaded nothing");

            // 2. A class added under the Soldier, in a script of its own: one Unity's compile doesn't list yet, which
            // waits for Play's end before anything is compiled, said so; the match plays on
            LogAssert.Expect(LogType.Warning, new System.Text.RegularExpressions.Regex(@"this change to Identities\.Game waits until Play ends \(Assets/Game/Veteran\.cs is new\)"));
            Write(Veteran, VeteranText);
            yield return Until(() => PurrLive.Waiting.ContainsKey("Identities.Game"), Limit, "the class added to wait for Play's end");
            StringAssert.Contains("Veteran.cs is new", PurrLive.Waiting["Identities.Game"]);
            // The match plays on as it was built: thirty more shots, a second of ticks (frames come faster than ticks
            // in batch mode, so a count of frames is no measure of them)
            var shots = sergeant.shots;
            yield return Until(() => sergeant.shots >= shots + 30, 60, "the match to play on as it was built");
            Assert.AreEqual(1, runner.buildsTaken, "and nothing of the class is taken in");
            Assert.AreEqual(-1, runner.schema.TypeIndex("Identities.Veteran"), "the match has no Veteran yet");
            SessionState.SetInt(ShotsKey, sergeant.shots);
        }

        // The next Play, with the Veteran compiled as the last one ended: the match it was stopped in, its game built
        // with the class added
        IEnumerator AddedAndResumed()
        {
            var stopped = SessionState.GetInt(ShotsKey, -1);
            var written = SessionState.GetString(MedicKey, "");
            Assert.IsNotEmpty(written, "the Medic's script as it was is kept");
            original[MedicScript] = written; // What a failure here puts back (PutBack), with the Veteran gone
            yield return PlayBarracks();
            Assert.IsTrue(PurrResume.Resumed, PurrResume.LastSaid);
            Assert.That(sergeant.shots, Is.InRange(stopped - 3, stopped + 1800), "the sergeant's shots go on from where it was stopped");
            Assert.GreaterOrEqual(runner.schema.TypeIndex("Identities.Veteran"), 0, "the game has the Veteran now");
            Assert.IsNotNull(typeof(Medic).Assembly.GetType("Identities.Veteran"), "...and so do the scripts Unity loaded");
            var taken = new System.Collections.Generic.List<int>();
            yield return Hits(1, taken);
            Assert.AreEqual(1, taken[0], "the Medic's armor is in the game as built from the scripts");
            // The project as it was, before Play ends: Unity compiles and loads it then
            PutBack();
            AssetDatabase.Refresh();
        }
    }
}
