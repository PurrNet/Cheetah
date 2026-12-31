// A game changed while it plays: the editor builds it as it would
// outside Play, and the match that plays takes the build in and goes on with its state and the new code. A build
// that fails leaves the match as it was, with the error at its file and line, and the build that fixes it is taken
// in. A change to the game's types carries the match over by names and leaves the C# purr writes of them for Play's
// end. A change no match can go on across starts the game over, saying why.
//
// An EditMode test, because the editor's own half is what is tested: a file is changed and Unity told of it, as its
// import of a saved file tells it, and nothing of the build or of the match is called by hand.

using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Kept;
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
        const string Scene = "Assets/Scenes/Arena.unity";
        const string Handler = "Assets/Game/Spawning.purr";
        const string Broken = "Assets/Game/Broken.purr";
        const string Extra = "Assets/Game/Extra.purr";
        const string Reach = "Assets/Game/Reach.purr";
        const string Flies = "velocity = launched.velocity }";
        const string BallScript = "Assets/Game/Ball.cs";
        const string MoverScript = "Assets/Game/Mover.cs";
        const string TurnsHome = "if (age < outFor) return;";
        const string GateScript = "Assets/Game/Gate.cs", Opens = "if (Input.GetKeyDown(openKey)) opened++;";
        const string KeyScript = "Assets/Common/SpareKey.cs", Key = "KeyCode.K"; // In an assembly of its own
        const string OtherKeyRead = "keyboard.l."; // ...and another, as the lowered game reads it
        const string Travelled = "public float travelled;";
        const string Lowered = "Library/Purr/csharp/Identities.Game";
        // A layout change recompiles the game, which takes over five minutes on slow Linux runners.
        const double Limit = 600;
        const int CompileSeconds = 120;

        static string Project => PurrSettings.ProjectFolder;

        static void Build(string what)
        {
            Assert.IsTrue(PurrBuild.Now(), $"{what}, the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
        }

        // A file of the game's is written and Unity told, as its import of a file saved in another program tells it
        static void Write(string asset, string text)
        {
            File.WriteAllText(Path.Combine(Project, asset), text);
            AssetDatabase.ImportAsset(asset);
        }

        static void Remove(string asset)
        {
            if (File.Exists(Path.Combine(Project, asset))) AssetDatabase.DeleteAsset(asset);
        }

        PurrRunner runner;
        Lookout lookout;
        Launcher launcher;
        int ticksSeen; // The simulation's own count of its ticks, as plain C# last read it
        bool dropped;  // ...which went back since it was last asked about

        // The scene's objects the test asks, found again where a match that started over had them made again
        bool Found()
        {
            if (lookout == null) lookout = Object.FindAnyObjectByType<Lookout>();
            if (launcher == null) launcher = Object.FindAnyObjectByType<Launcher>();
            return lookout != null && launcher != null;
        }

        // Unity's own compile of the scripts finished since it was last asked about. Its end is what is counted: Unity 7
        // starts one in Play and finishes it after, and EditorApplication.isCompiling is true until the scripts' load.
        bool unityCompiled;

        void UnityCompiles(object context)
        {
            unityCompiled = true;
        }

        // One frame of the editor, with the match followed: whether its count of ticks ever went back
        IEnumerator Frame()
        {
            yield return null;
            if (!Found()) yield break;
            if (lookout.ticks < ticksSeen) dropped = true;
            ticksSeen = lookout.ticks;
        }

        IEnumerator Until(Func<bool> done, double seconds, string what)
        {
            var started = EditorApplication.timeSinceStartup;
            while (!done())
            {
                if (EditorApplication.timeSinceStartup - started > seconds) Assert.Fail($"waited {seconds} seconds for {what} ({AsSeen()})");
                yield return Frame();
            }
        }

        // What a wait that ran out says of the match as plain C# sees it
        string AsSeen()
        {
            var lookouts = SceneObjects.All<Lookout>(inactive: true);
            var ticks = string.Join(" ", lookouts.Select(l => $"{l.ticks}{(l.isActiveAndEnabled ? "" : " (inactive)")} in {l.gameObject.scene.name}"));
            var state = runner != null ? $"the session's state {runner.status.state}, builds taken {runner.buildsTaken}, started over {runner.buildsStartedOver}" : "no runner";
            return $"{lookouts.Length} Lookout(s) with ticks {ticks}; {UnityEngine.SceneManagement.SceneManager.sceneCount} scene(s) loaded; {state}";
        }

        // The build the editor starts of itself for what changed, to its end
        IEnumerator Built(string what)
        {
            var builds = PurrBuild.Builds;
            yield return Until(() => PurrBuild.Builds > builds && !PurrBuild.Building, Limit, $"the editor to build the game of itself, {what}");
        }

        float reached; // How far from the launcher the last shot's ball got
        float flown;   // Its speed as it flew out, as plain C# read it of the match; 0 where no frame came then

        // The last shot's ball flew out `nominal` far: its speed times the seconds it flies out. What is compared is
        // what the frames showed of it, so a frame that came late near its turn shows less: a tenth of a second late
        // is allowed for, which still tells each distance the tests use (1.6 apart) from the next. Where the speed
        // the handler gave the ball, read exactly of its Mover as it flew out, is by itself what takes a ball that
        // far in the game's own 0.4 seconds, the handler is told by that, and of the frames only that they showed
        // it get no further is asked: a machine with much else to do makes a late frame any length.
        void Reached(float nominal, string what)
        {
            var told = flown > 0 && Mathf.Abs(flown * 0.4f - nominal) < 0.01f;
            Assert.That(reached, Is.InRange(told ? 0.05f : nominal - 1.1f, nominal + 0.35f), $"{what} (its Mover's speed as it flew out read as {flown})");
        }

        // The launcher the test has shows an entity of the match that plays now. One of a match that ended (a game
        // that started over has its scene loaded again, and the old one goes as the new one has come) shows none,
        // and a command called on it is refused in words.
        bool Launches()
        {
            return Found() && launcher.isActiveAndEnabled && launcher.entity != default;
        }

        // A shot, and how far its ball flies out before it turns home: 0.4 seconds at the handler's speed
        IEnumerator Shot()
        {
            yield return Until(() => Launches() && Object.FindAnyObjectByType<Ball>() == null, 60, "the launcher to show its entity of the match, with no ball in flight");
            var from = launcher.transform.position;
            launcher.Fire(new Vector3(0, 0, 1));
            Ball ball = null;
            yield return Until(() => (ball = Object.FindAnyObjectByType<Ball>()) != null, 30, "a Ball to be made for the shot");
            reached = 0;
            flown = 0;
            var mover = ball.GetComponent<Mover>();
            var started = EditorApplication.timeSinceStartup;
            while (ball != null && ball.isActiveAndEnabled && ball.GetComponent<PurrEntity>().showing)
            {
                // The ball's Mover has the handler's velocity until the ball turns home, which is no sooner than
                // its age reaching outFor in any game these tests build. A float plain C# reads is the frame's
                // blend of the last tick's value and this one's, so in the tick of the turn the age read is still
                // under outFor while the velocity read is between the handler's and the one home: it is read a
                // tenth of a second clear of that tick, where both ticks have the handler's and their blend is it
                if (flown == 0 && mover != null && ball.age < ball.outFor - 0.1f && mover.velocity != Vector3.zero) flown = mover.velocity.magnitude;
                reached = Mathf.Max(reached, Vector3.Distance(ball.transform.position, from));
                if (EditorApplication.timeSinceStartup - started > 30) Assert.Fail("the ball never came home");
                yield return Frame();
            }
        }

        Exception failure; // What ended the steps early

        // Runs `steps` to their end, or to the first thing in them that fails, which is kept and not thrown yet:
        // the game is put back and built as it was before Play ends, and the failure said then. Thrown through
        // Play's end, it would leave the C# purr wrote of the changed game for Unity to compile as Play ends, and
        // the script reload that follows takes the test's result with it.
        IEnumerator Guarded(IEnumerator steps)
        {
            var running = new Stack<IEnumerator>();
            running.Push(steps);
            while (running.Count > 0)
            {
                object next = null;
                var more = false;
                try
                {
                    more = running.Peek().MoveNext();
                    if (more) next = running.Peek().Current;
                }
                catch (Exception e)
                {
                    failure = e;
                    yield break;
                }
                if (!more) running.Pop();
                else if (next is IEnumerator inner) running.Push(inner);
                else yield return next;
            }
        }

        // The project's game as it was before the test: the files it changes as they were, and those it adds gone
        readonly Dictionary<string, string> original = new Dictionary<string, string>();

        string Original(string asset)
        {
            if (!original.TryGetValue(asset, out var text)) original[asset] = text = File.ReadAllText(Path.Combine(Project, asset));
            return text;
        }

        // Whether a script was written back or taken away, which Unity is still to compile
        bool PutBack()
        {
            var scripts = false;
            foreach (var file in original)
            {
                var path = Path.Combine(Project, file.Key);
                if (File.ReadAllText(path) == file.Value) continue;
                File.WriteAllText(path, file.Value);
                scripts |= file.Key.EndsWith(".cs");
            }
            foreach (var asset in new[] { Broken, Extra, Reach, Veteran, First })
            {
                var path = Path.Combine(Project, asset);
                scripts |= asset.EndsWith(".cs") && File.Exists(path);
                File.Delete(path);
                File.Delete(path + ".meta");
            }
            return scripts;
        }

        // With Unity's own default (Recompile And Continue Playing) as with Recompile After Finished Playing: the package
        // holds the scripts' load while a match plays. Only an editor told to end Play has no match to go on
        static void NeedsPlayToGoOn()
        {
            if (PurrBuild.ScriptsWhilePlaying != 2) return;
            Assert.Ignore("Preferences > General > Script Changes While Playing is Stop Playing And Recompile, which ends the match the test is of");
        }

        // A test that failed or was ended at its time limit leaves nothing of what it wrote either. A script it put
        // back or took away is compiled and loaded before the next test, whose build would otherwise lower the
        // scripts Unity's last compile listed, the one taken away among them; and so is the generated C# of the
        // game built from them, where its types changed. (Unity's test runner lets the scripts load only while a
        // test yields WaitForDomainReload, and only from the test's own method, not one it calls.)
        [UnityTearDown]
        public IEnumerator AsItWas()
        {
            var scripts = PutBack();
            PurrSettings.instance.resumePlay = false;
            PurrSettings.instance.lowerWhilePlaying = true;
            PurrResume.Forget();
            if (!scripts && !HintTests.Compiling) yield break;
            if (Application.isPlaying) yield return new ExitPlayMode();
            AssetDatabase.Refresh();
            yield return null;
            if (HintTests.Compiling) yield return new WaitForDomainReload();
            PurrBuild.Now();
            yield return null;
            if (HintTests.Compiling) yield return new WaitForDomainReload();
        }

        // What a test's steps in Play came to, kept where a load of the scripts leaves it (Ended)
        const string FailedKey = "Identities.LiveTests.Failed";
        const string DoneKey = "Identities.LiveTests.Done";
        const string OptionsKey = "Identities.LiveTests.Options";

        // The steps of a test in Play, to Play's end, and the project as it was whatever became of them. A test
        // hands on each thing this yields itself (`while (play != null && play.MoveNext()) yield return
        // play.Current;`): Unity's test runner enters and leaves Play only for an instruction the test's own method
        // yields, not one of a method it calls. Then it calls Ended.
        IEnumerator InPlay(IEnumerator steps)
        {
            if (SessionState.GetInt(OptionsKey, -1) < 0) // The first Play of a test: the options as the project has them
            {
                SessionState.SetInt(OptionsKey, (EditorSettings.enterPlayModeOptionsEnabled ? 1 : 0) | ((int)EditorSettings.enterPlayModeOptions << 1));
            }
            SessionState.EraseString(FailedKey);
            SessionState.SetBool(DoneKey, false);
            failure = null;
            runner = null;
            lookout = null;
            launcher = null;
            ticksSeen = 0;
            UnityEditor.Compilation.CompilationPipeline.compilationFinished += UnityCompiles;
            var guarded = Guarded(steps);
            while (guarded.MoveNext()) yield return guarded.Current;
            UnityEditor.Compilation.CompilationPipeline.compilationFinished -= UnityCompiles;
            LogAssert.ignoreFailingMessages = false;
            if (failure == null) SessionState.SetBool(DoneKey, true);
            else
            {
                SessionState.SetString(FailedKey, failure.ToString());
                if (Application.isPlaying)
                {
                    // Something failed while the game played: the project as it was, built so before Play ends
                    PutBack();
                    AssetDatabase.Refresh();
                    PurrBuild.Now();
                }
            }
            if (Application.isPlaying) yield return new ExitPlayMode();
        }

        // What a test does once its steps in Play are over and Unity is done with the scripts. Unity compiles what
        // changed while it played as Play ends, where it is set to, and loads the scripts again: its test runner
        // then goes on with the test's own method from where it was, with none of its variables and with another
        // object of this class. So nothing here, and nothing a test does after its steps, is of either.
        // The package builds as soon as Unity has compiled, and the C# purr writes in that build may wait to be compiled
        // by the time the test goes on: with WaitForDomainReload, as Unity compiles nothing while a test does without it.
        static void Ended()
        {
            var options = SessionState.GetInt(OptionsKey, -1);
            if (options >= 0)
            {
                EditorSettings.enterPlayModeOptionsEnabled = (options & 1) != 0;
                EditorSettings.enterPlayModeOptions = (EnterPlayModeOptions)(options >> 1);
                SessionState.EraseInt(OptionsKey);
            }
            LogAssert.ignoreFailingMessages = false;
            var failed = SessionState.GetString(FailedKey, "");
            var done = SessionState.GetBool(DoneKey, false);
            SessionState.EraseString(FailedKey);
            SessionState.EraseBool(DoneKey);
            if (failed.Length > 0) Assert.Fail("while the game played: " + failed);
            Assert.IsTrue(done, "the test's steps in Play ran to their end");
            Assert.IsFalse(Application.isPlaying);
            Assert.IsFalse(PurrBuild.ScriptsHeld, "Unity loads scripts again once Play ended");
            Assert.IsFalse(PurrLive.Compiling);
            Build("with the project as it was");
        }

        // Play, with the match at its first second: from the game's scene, with an empty scene open beside it where
        // `another`
        IEnumerator Play(bool another = false)
        {
            Build("as the project is");
            Assert.IsFalse(PurrBuild.GeneratedWaits, "nothing of the game's C# waits for Unity before Play");
            EditorSceneManager.OpenScene(Scene, OpenSceneMode.Single);
            if (another) EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Additive);
            EditorSettings.enterPlayModeOptionsEnabled = true;
            EditorSettings.enterPlayModeOptions = EnterPlayModeOptions.DisableDomainReload | EnterPlayModeOptions.DisableSceneReload;
            Seen.Reset();
            yield return new EnterPlayMode();
            Session.Start(); // The scene has no runner of its own, and the one made for it starts no match by itself
            Assert.IsTrue(Application.isPlaying, "the editor entered Play");
            yield return Until(() => (runner = PurrRunner.current) != null && Found() && lookout.ticks > 30, 60, "the match to play its first second");
        }

        [UnityTest, Timeout(900000)]
        public IEnumerator AGameChangedWhileItPlaysIsBuiltAndTheMatchGoesOnWithIt()
        {
            var written = Original(Handler);
            StringAssert.Contains(Flies, written);
            var play = InPlay(Changes(written));
            while (play != null && play.MoveNext()) yield return play.Current;
            // purr wrote the C# of the game's types again, twice, the second time as it was: Unity compiles it as
            // Play ends, and loads the scripts again (Ended)
            if (HintTests.Compiling) yield return new WaitForDomainReload();
            Ended();
        }

        IEnumerator Changes(string written)
        {
            {
                yield return Play();
                var scout = lookout.GetComponent<Scout>();
                Assert.IsTrue(PurrBuild.ScriptsHeld, "while a match plays, Unity's load of changed scripts waits for Play's end");

                // The match's own state, to be kept: a list three values were put in, a shot counted, and what this
                // machine alone asked of its view
                scout.Count(5, 3);
                lookout.Ask(7);
                yield return Shot();
                Reached(1.6f, "a ball of the game as it is flies out at 4 for 0.4 seconds");
                yield return Until(() => lookout.counted == 3 && lookout.answered == 15 && lookout.last.shots == 1, 30, "the match to have what it was told");
                Assert.AreEqual(0, runner.buildsTaken + runner.buildsStartedOver, "no build came while nothing changed");

                // 1. A .purr file changed: the ball flies twice as fast. Built with nothing asked, and taken in.
                dropped = false;
                var before = lookout.ticks;
                var changedAt = EditorApplication.timeSinceStartup;
                Write(Handler, written.Replace(Flies, "velocity = launched.velocity * 2 }"));
                yield return Until(() => PurrBuild.Building, 30, "the editor to start a build for the file that changed while the game plays");
                var buildingAt = EditorApplication.timeSinceStartup;
                yield return Until(() => runner.buildsTaken == 1, Limit, "the match to take the new build in");
                var takenAt = EditorApplication.timeSinceStartup;
                yield return Until(() => !PurrBuild.Building, Limit, "the build to have ended");
                Assert.AreEqual("purr: reloaded", runner.lastBuildSaid, "the same data layout: the match goes on where it is");
                Assert.AreEqual(0, runner.buildsStartedOver);
                Assert.IsFalse(PurrBuild.HasErrors);
                Assert.IsFalse(PurrBuild.GeneratedWaits, "a handler's body changed: the C# of the game's types is the bytes it was");
                Assert.IsFalse(dropped, "the match played on through the build, its ticks never going back");
                Assert.Greater(lookout.ticks, before, "and it went on");
                var during = lookout.ticks - before;
                yield return Shot();
                Reached(3.2f, "the next ball flies out at 8: the new handler runs");
                Assert.AreEqual(3, lookout.counted, "the list kept its values");
                Assert.AreEqual(18, lookout.countSum);
                Assert.AreEqual(2, lookout.last.shots, "the launcher kept its count, and counted the new shot");
                Assert.AreEqual(15, lookout.answered, "this machine's own state stayed");
                Assert.IsFalse(dropped);
                Debug.Log($"[measured] a .purr file changed while the game plays, Unity {Application.unityVersion}: the build started {buildingAt - changedAt:F2} seconds after Unity was told of the file, and the match had taken it in {takenAt - changedAt:F2} seconds after, {during} ticks of the match played meanwhile");

                // 2. A build that fails: the match plays on as it was, and the error is at its file and line. The
                // handler changed with it (three times as fast), which the failed build takes nowhere.
                LogAssert.ignoreFailingMessages = true; // The error is the Console's, and this test asks the build for it
                File.WriteAllText(Path.Combine(Project, Handler), written.Replace(Flies, "velocity = launched.velocity * 3 }"));
                Write(Broken, "// A file with an error on its third line\n\nsingleton Broken { nope n; }\n");
                AssetDatabase.ImportAsset(Handler);
                yield return Built("with an error in it");
                Assert.IsTrue(PurrBuild.HasErrors, "the game with an error in it doesn't build");
                var error = PurrBuild.Messages.FirstOrDefault(m => m.error);
                Assert.AreEqual(Broken, error.file, error.text);
                Assert.AreEqual(3, error.line, error.text);
                for (var i = 0; i < 30; i++) yield return Frame();
                Assert.AreEqual(1, runner.buildsTaken, "nothing of a build that failed is taken in");
                Assert.AreEqual(0, runner.buildsStartedOver);
                Assert.IsFalse(dropped, "the match plays on");
                yield return Shot();
                Reached(3.2f, "as it was last built: a ball still flies out at 8");
                Assert.AreEqual(3, lookout.last.shots);

                // ...and its fix: built of itself again, and taken in
                Remove(Broken);
                yield return Until(() => runner.buildsTaken == 2, Limit, "the match to take in the build that fixed the error");
                yield return Until(() => !PurrBuild.Building, Limit, "the build to have ended");
                LogAssert.ignoreFailingMessages = false;
                Assert.IsFalse(PurrBuild.HasErrors, "the error is gone");
                Assert.IsFalse(PurrBuild.Messages.Any(m => m.error));
                Assert.AreEqual(0, runner.buildsStartedOver);
                yield return Shot();
                Reached(4.8f, "the ball flies out at 12 now");
                Assert.AreEqual(4, lookout.last.shots);
                Assert.AreEqual(3, lookout.counted);
                Assert.IsFalse(dropped);

                // 3. The game's types change (a singleton it hadn't, and a system that counts in it): another data
                // layout, which the match is carried over to by names. The C# purr writes of the types changed, and
                // waits for Play's end; what plain C# reads of a simulated class is found by its name, and goes on.
                before = lookout.ticks;
                Write(Extra, "// A singleton the game hadn't: another data layout\nsingleton Extra { int count; }\n\nsystem CountExtra(mut Extra extra)\n{\n    extra.count += 1;\n}\n");
                yield return Until(() => runner.buildsTaken == 3, Limit, "the match to take in the build with another data layout");
                yield return Until(() => !PurrBuild.Building, Limit, "the build to have ended");
                StringAssert.StartsWith("purr: reloaded, and carried the game over to its new data layout", runner.lastBuildSaid);
                Assert.AreEqual(0, runner.buildsStartedOver);
                Assert.IsTrue(PurrBuild.GeneratedWaits, "the C# of the game's types was written again, for Unity to compile when Play ends");
                for (var i = 0; i < 30; i++) yield return Frame();
                Assert.IsFalse(dropped, "the match was carried over: its ticks never went back");
                Assert.Greater(lookout.ticks, before);
                Assert.AreEqual(3, lookout.counted, "the list was carried over");
                Assert.AreEqual(18, lookout.countSum);
                yield return Shot();
                Reached(4.8f, "as the shot before it");
                Assert.AreEqual(5, lookout.last.shots, "the launcher's count was carried over, and plain C# reads it still");

                // 4. A change no match can go on across: code that reaches the Transform of everything with a
                // Health, the Patient's among them, whose entity the build before made without its own.
                // The game starts over, and says why.
                before = lookout.ticks;
                Write(Reach, "// Reaches the Transform of every entity with a Health\nsystem Reach(mut Identities.Health health, Transform transform)\n{\n    if (transform.localPosition.x > 1000000.0) health.value = 0;\n}\n");
                yield return Until(() => runner.buildsStartedOver == 1, Limit, "the game to start over with a build its match can't be carried to");
                yield return Until(() => !PurrBuild.Building, Limit, "the build to have ended");
                StringAssert.Contains("started over: the new build uses the Transform of", runner.lastBuildSaid);
                Assert.AreEqual(3, runner.buildsTaken);
                // The scene of the match that ended goes as the new match's has come: it was the only one loaded, which
                // Unity keeps, and would stay beside the new one with nothing shown through it
                yield return Until(() => UnityEngine.SceneManagement.SceneManager.sceneCount == 1 && Found(), 60, "the scene of the match that ended to be gone, and the new match's to be the one loaded");
                yield return Until(() => Found() && lookout.ticks > 5 && lookout.ticks < before, 60, "the new match to play from its start");
                yield return Until(() => Found() && lookout.counted == 0 && lookout.last.shots == 0, 30, "the new match to be seen with nothing of the last one");
                Assert.AreSame(runner, PurrRunner.current, "the runner is the one that was: the game started over inside it");
                dropped = false;
                yield return Shot();
                Reached(4.8f, "the new match is of the newest build");
                Assert.AreEqual(1, lookout.last.shots);
                Assert.IsFalse(dropped, "and plays on");

                // The project as it was, built and taken while the game still plays: the C# of its types is the
                // bytes it was before Play ends, so Unity has nothing to compile after
                File.WriteAllText(Path.Combine(Project, Handler), written);
                AssetDatabase.ImportAsset(Handler);
                Remove(Extra);
                Remove(Reach);
                yield return Until(() => runner.buildsTaken + runner.buildsStartedOver == 5 && !PurrBuild.Building, Limit, "the game as it was to be built and taken");
                Assert.IsFalse(PurrBuild.HasErrors);
                yield return Shot();
                Reached(1.6f, "a ball flies out at 4 again");
            }
        }

        // Simulated C# changed while a match plays, in an editor that leaves a changed script for Play's end: the code of
        // a simulated method goes into the match with no script loaded by Unity; a view's code says that it waits; a field
        // added to a simulated class waits for Play's end, said so, with the game as it was built still taking a .purr
        // file's change; undone, the class's code goes in again; a C# error is said at its line and leaves the match
        // playing, and its fix goes in.
        [UnityTest, Timeout(900000)]
        public IEnumerator ASimulatedMethodsCodeChangedWhileItPlaysGoesInWithNoScriptLoaded()
        {
            NeedsPlayToGoOn();
            var handler = Original(Handler);
            var ball = Original(BallScript);
            var mover = Original(MoverScript);
            StringAssert.Contains(TurnsHome, ball);
            StringAssert.Contains(Travelled, mover);
            StringAssert.Contains(Flies, handler);
            var play = InPlay(Scripts(handler, ball, mover));
            while (play != null && play.MoveNext()) yield return play.Current;
            // Unity compiles what changed while it played, as it would have without any of this: the scripts are the
            // bytes they were, so what it loads is what was loaded (Ended)
            if (HintTests.Compiling) yield return new WaitForDomainReload();
            Ended();
        }

        IEnumerator Scripts(string handler, string ball, string mover)
        {
            yield return Play();
            var loaded = typeof(Ball).Assembly;
            yield return Shot();
            Reached(1.6f, "a ball of the game as it is flies out at 4 for 0.4 seconds");
            Assert.AreEqual(0, runner.buildsTaken + runner.buildsStartedOver);
            lookout.GetComponent<Scout>().Count(5, 3);
            yield return Until(() => lookout.counted == 3 && lookout.last.shots == 1, 30, "the match to have what it was told");

            // 1. The code of a simulated method: the ball flies out twice as long before it turns home
            unityCompiled = dropped = false;
            var compiles = PurrLive.Compiles;
            var changedAt = EditorApplication.timeSinceStartup;
            Write(BallScript, ball.Replace(TurnsHome, "if (age < outFor * 2) return;"));
            yield return Until(() => PurrLive.Compiles > compiles, Limit, "Unity's compiler to have been run for the script's assembly");
            var loweredAt = EditorApplication.timeSinceStartup;
            Assert.IsFalse(PurrLive.HasErrors, string.Join("\n", PurrLive.Errors.Select(e => e.text)));
            Assert.IsEmpty(PurrLive.Waiting, "a method's code alone waits for nothing");
            yield return Until(() => runner.buildsTaken == 1, Limit, "the match to take in the build with the method's new code");
            var takenAt = EditorApplication.timeSinceStartup;
            yield return Until(() => !PurrBuild.Building, Limit, "the build to have ended");
            StringAssert.StartsWith("purr: reloaded", runner.lastBuildSaid);
            Assert.AreEqual(0, runner.buildsStartedOver);
            Assert.IsFalse(PurrBuild.HasErrors);
            Assert.IsFalse(PurrBuild.GeneratedWaits, "the C# purr writes of the game's types is the bytes it was");
            Assert.IsFalse(dropped, "the match played on");
            yield return Shot();
            Reached(3.2f, "the next ball flies out for 0.8 seconds: the method's new code runs in the match");
            Assert.AreEqual(2, lookout.last.shots, "the match kept its state");
            Assert.AreEqual(3, lookout.counted);
            Assert.IsFalse(unityCompiled, "Unity compiled nothing meanwhile");
            Assert.AreSame(loaded, typeof(Ball).Assembly, "and loaded nothing: the game's assembly is the one that was");
            var firstCompile = PurrLive.LastSeconds;

            // 1b. A new [Simulate] method and helper added to Ball while playing: doubles how fast age climbs, so
            // the ball turns home after 0.4 s (1.6 m) again with no Unity compile or script reload
            compiles = PurrLive.Compiles;
            var ballWithMethod = ball
                .Replace(TurnsHome, "if (age < outFor * 2) return;")
                .Replace("        }\n    }\n}", "        }\n\n        float ExtraAge(float dt) => dt;\n\n        [Simulate]\n        void AgeFaster()\n        {\n            age += ExtraAge(Match.deltaTime);\n        }\n    }\n}")
                .Replace("        }\r\n    }\r\n}", "        }\r\n\r\n        float ExtraAge(float dt) => dt;\r\n\r\n        [Simulate]\r\n        void AgeFaster()\r\n        {\r\n            age += ExtraAge(Match.deltaTime);\r\n        }\r\n    }\r\n}");
            StringAssert.Contains("AgeFaster", ballWithMethod);
            Write(BallScript, ballWithMethod);
            yield return Until(() => PurrLive.Compiles > compiles, Limit, "Unity's compiler to have been run for the new simulated method");
            Assert.IsFalse(PurrLive.HasErrors, string.Join("\n", PurrLive.Errors.Select(e => e.text)));
            Assert.IsEmpty(PurrLive.Waiting, "adding a new [Simulate] method and helper waits for nothing");
            yield return Until(() => runner.buildsTaken == 2, Limit, "the match to take in the build with the new simulated method");
            yield return Until(() => !PurrBuild.Building, Limit, "the build to have ended");
            StringAssert.StartsWith("purr: reloaded", runner.lastBuildSaid);
            Assert.AreEqual(0, runner.buildsStartedOver);
            Assert.IsFalse(PurrBuild.HasErrors);
            Assert.IsFalse(PurrBuild.GeneratedWaits);
            Assert.IsFalse(dropped, "the match played on");
            yield return Shot();
            Reached(1.6f, "the new [Simulate] method and helper ran in the match, halving the flight time to 0.4 seconds");
            Assert.AreEqual(3, lookout.last.shots, "the match kept its state");
            Assert.AreEqual(3, lookout.counted);
            Assert.IsFalse(unityCompiled, "Unity compiled nothing meanwhile");
            Assert.AreSame(loaded, typeof(Ball).Assembly, "and loaded nothing: the game's assembly is the one that was");

            // 1c. A view's code alone: plain C#, which waits for Play's end and says so. Nothing is built of it
            compiles = PurrLive.Compiles;
            var had = PurrBuild.Builds;
            LogAssert.Expect(LogType.Log, new System.Text.RegularExpressions.Regex("no simulated code changed in Assets/Game/Ball\\.cs, so the match goes on as it was"));
            StringAssert.Contains("if (probe == null) return;", ballWithMethod);
            Write(BallScript, ballWithMethod.Replace("if (probe == null) return;", "if (probe == null || probe.builds < 0) return;"));
            yield return Until(() => PurrLive.Compiles > compiles, Limit, "Unity's compiler to have been run for the view's code");
            Assert.IsEmpty(PurrLive.Waiting);
            for (var i = 0; i < 60; i++) yield return Frame();
            Assert.AreEqual(had, PurrBuild.Builds, "nothing is built of a view's code");
            Assert.AreEqual(2, runner.buildsTaken);

            // 2. A field added to a simulated class: more than code. It waits for Play's end, said so, and the
            // lowered game is the bytes it was, so the rest of the game still builds: a .purr file's change goes in.
            var lowered = File.ReadAllBytes(Path.Combine(Project, Lowered + ".purr"));
            var facts = File.ReadAllBytes(Path.Combine(Project, Lowered + ".identities.json"));
            var builds = PurrBuild.Builds;
            compiles = PurrLive.Compiles;
            LogAssert.Expect(LogType.Warning, new System.Text.RegularExpressions.Regex("this change to Identities\\.Game waits until Play ends \\(fields, simulated methods or commands changed in Identities\\.Mover\\)"));
            Write(MoverScript, mover.Replace(Travelled, "public int bumps;\n        " + Travelled));
            yield return Until(() => PurrLive.Compiles > compiles, Limit, "Unity's compiler to have been run for the class with another field");
            Assert.IsTrue(PurrLive.Waiting.ContainsKey("Identities.Game"), "a field of a simulated class waits for Play's end");
            StringAssert.Contains("Identities.Mover", PurrLive.Waiting["Identities.Game"]);
            CollectionAssert.AreEqual(lowered, File.ReadAllBytes(Path.Combine(Project, Lowered + ".purr")), "the lowered game is put back as it was");
            CollectionAssert.AreEqual(facts, File.ReadAllBytes(Path.Combine(Project, Lowered + ".identities.json")));
            for (var i = 0; i < 60; i++) yield return Frame();
            Assert.AreEqual(builds, PurrBuild.Builds, "and nothing is built of it");
            Assert.AreEqual(2, runner.buildsTaken);
            Write(Handler, handler.Replace(Flies, "velocity = launched.velocity * 2 }"));
            yield return Until(() => runner.buildsTaken == 3, Limit, "the match to take in a .purr file's change while the C# waits");
            yield return Until(() => !PurrBuild.Building, Limit, "the build to have ended");
            yield return Shot();
            Reached(3.2f, "the ball flies out at 8 for 0.4 seconds: the handler's change, and the new method as it last went in");
            Assert.AreEqual(4, lookout.last.shots);

            // ...and undone, the class is what the loaded scripts were made for again
            compiles = PurrLive.Compiles;
            Write(MoverScript, mover);
            yield return Until(() => PurrLive.Compiles > compiles, Limit, "Unity's compiler to have been run for the class as it was");
            Assert.IsEmpty(PurrLive.Waiting, "nothing waits any more");

            // 3. A C# error: said at its line, and the match plays on as it was built
            LogAssert.ignoreFailingMessages = true;
            compiles = PurrLive.Compiles;
            builds = PurrBuild.Builds;
            Write(BallScript, ball.Replace(TurnsHome, "if (age < outFor * 1.5f return;"));
            yield return Until(() => PurrLive.Compiles > compiles, Limit, "Unity's compiler to have been run for the script with an error");
            Assert.IsTrue(PurrLive.HasErrors);
            Assert.IsNotEmpty(PurrLive.Errors);
            Assert.AreEqual(BallScript, PurrLive.Errors[0].file, PurrLive.Errors[0].text);
            Assert.AreEqual(ball.Substring(0, ball.IndexOf(TurnsHome, StringComparison.Ordinal)).Count(c => c == '\n') + 1, PurrLive.Errors[0].line, PurrLive.Errors[0].text);
            for (var i = 0; i < 60; i++) yield return Frame();
            Assert.AreEqual(builds, PurrBuild.Builds, "nothing is built of a script with an error");
            Assert.AreEqual(3, runner.buildsTaken);
            Assert.IsFalse(dropped, "the match plays on");
            // ...and its fix goes in
            Write(BallScript, ball.Replace(TurnsHome, "if (age < outFor * 1.5f) return;"));
            yield return Until(() => runner.buildsTaken == 4, Limit, "the match to take in the script's fix");
            yield return Until(() => !PurrBuild.Building, Limit, "the build to have ended");
            LogAssert.ignoreFailingMessages = false;
            Assert.IsFalse(PurrLive.HasErrors);
            Assert.IsEmpty(PurrLive.Errors);
            yield return Shot();
            Reached(4.8f, "the ball flies out at 8 for 0.6 seconds");
            Assert.AreEqual(5, lookout.last.shots);
            Assert.AreEqual(3, lookout.counted);
            Assert.IsFalse(unityCompiled, "Unity compiled nothing through all of it");
            Assert.AreSame(loaded, typeof(Ball).Assembly);
            Debug.Log($"[measured] a simulated method's code changed while the game plays, Unity {Application.unityVersion}: Unity's compiler had lowered its assembly {loweredAt - changedAt:F2} seconds after Unity was told of the script (the compile itself {firstCompile:F2} s, the first here; the seventh {PurrLive.LastSeconds:F2} s), and the match had taken the build in {takenAt - changedAt:F2} seconds after");

            // The project as it was, taken in while the game still plays
            File.WriteAllText(Path.Combine(Project, Handler), handler);
            AssetDatabase.ImportAsset(Handler);
            Write(BallScript, ball);
            yield return Until(() => runner.buildsTaken == 5 && !PurrBuild.Building && !PurrLive.Compiling, Limit, "the game as it was to be built and taken");
            yield return Shot();
            Reached(1.6f, "a ball flies out at 4 for 0.4 seconds again");
            Assert.AreEqual(0, runner.buildsStartedOver);
            Assert.IsFalse(PurrBuild.GeneratedWaits);
        }

        // An edit that went in, undone right before Play stops: the lowered game is the undone script's, though Unity may
        // have that compile in its cache and run no analyzer
        [UnityTest, Timeout(900000)]
        public IEnumerator PlayStoppedRightAfterAnUndoLeavesTheUndoneCode()
        {
            NeedsPlayToGoOn();
            var play = InPlay(Undone(Original(BallScript)));
            while (play != null && play.MoveNext()) yield return play.Current;
            if (HintTests.Compiling) yield return new WaitForDomainReload();
            var unity = SessionState.GetString(LoweredKey, "");
            SessionState.EraseString(LoweredKey);
            Assert.AreEqual(unity, File.ReadAllText(Path.Combine(Project, Lowered + ".purr")), "the lowered game is of the script as it is");
            Ended();
        }

        const string LoweredKey = "Identities.LiveTests.Lowered"; // The lowered game as Play found it

        static string Unique => $"// {Guid.NewGuid()}\n"; // At a script's end: Unity has no compile of it in its cache

        // When Unity 7 last wrote this assembly, which it compiles last of those a change to the game's has compiled
        static DateTime LastCompiled()
        {
            var folder = Path.Combine(Project, "Library/MSBuild/bin");
            return Directory.Exists(folder) ? Directory.GetFiles(folder, "Identities.EditorTests.dll", SearchOption.AllDirectories).Select(File.GetLastWriteTimeUtc).DefaultIfEmpty().Max() : default; // (none as it writes it)
        }

        // Unity 7 compiles a changed script in Play, for after it, and what it lowers is kept and nowhere else. Unity 6
        // compiles as Play ends
        IEnumerator LoweredAside(string part)
        {
#if UNITY_MSBUILD_ENABLED
            yield return Until(() => Aside().Contains(part), Limit, "Unity's own compile in Play to have lowered: " + part);
#else
            yield break;
#endif
        }

        // What the game's assembly Unity's build made last was lowered to
        static string Aside()
        {
            const string Game = "Identities.Game";
            var made = Directory.GetFiles(Path.Combine(Project, "Library/MSBuild/bin"), Game + ".dll", SearchOption.AllDirectories)
                .OrderByDescending(File.GetLastWriteTimeUtc).FirstOrDefault();
            var key = made == null ? null : AssemblyKey.Of(made);
            var purr = key == null ? null : Path.Combine(KeptLowerings.Of(Game, key), Game + PurrCSharp.PurrEnd);
            return File.Exists(purr) ? File.ReadAllText(purr) : "";
        }

        // A constant changed in another assembly, saved with a script that reads it: the compile here still has the old
        // one, and Unity's own in Play says so
        [UnityTest, Timeout(900000)]
        public IEnumerator AConstantOfAnotherAssemblyChangedInPlayIsInTheGameAfterIt()
        {
            NeedsPlayToGoOn();
            SessionState.SetString(GateKey, Original(GateScript));
            SessionState.SetString(KeyKey, Original(KeyScript));
            var play = InPlay(ConstantChanged(Original(GateScript), Original(KeyScript)));
            while (play != null && play.MoveNext()) yield return play.Current;
            if (HintTests.Compiling) yield return new WaitForDomainReload();
            // (Unity loaded the scripts: AsItWas puts these back)
            original[GateScript] = SessionState.GetString(GateKey, "");
            original[KeyScript] = SessionState.GetString(KeyKey, "");
            Ended();
            StringAssert.Contains(OtherKeyRead, File.ReadAllText(Path.Combine(Project, Lowered + ".purr")), "the lowered game has the constant as it is");
        }

        const string GateKey = "Identities.LiveTests.Gate", KeyKey = "Identities.LiveTests.Key"; // The scripts as they were

        IEnumerator ConstantChanged(string gate, string key)
        {
            StringAssert.Contains(Opens, gate);
            StringAssert.Contains(Key, key);
            yield return Play();
            File.WriteAllText(Path.Combine(Project, KeyScript), key.Replace(Key, "KeyCode.L"));
            File.WriteAllText(Path.Combine(Project, GateScript), gate.Replace(Opens, Opens + " if (Input.GetKey(SpareKey.Code)) opened++;") + Unique);
            AssetDatabase.Refresh(); // One save of both: Unity 7 leaves a second one's compile for Play's end
            yield return Until(() => runner.buildsTaken == 1 && !PurrBuild.Building, Limit, "the match to take in the edit");
            yield return LoweredAside(OtherKeyRead);
        }

        IEnumerator Undone(string ball)
        {
            var lowered = Path.Combine(Project, Lowered + ".purr");
            SessionState.SetString(LoweredKey, File.ReadAllText(lowered));
            yield return Play();
            Write(BallScript, ball.Replace(TurnsHome, "if (age < outFor * 2) return;") + Unique);
            yield return Until(() => runner.buildsTaken == 1 && !PurrBuild.Building, Limit, "the match to take in the edit");
            yield return LoweredAside("outFor * 2");
            Assert.AreNotEqual(SessionState.GetString(LoweredKey, ""), File.ReadAllText(lowered));
            Write(BallScript, ball);
        }

        // With C# in Play off, what Unity 7 compiles in Play for after it stays out of the match, and other changes go in
        [UnityTest, Timeout(900000)]
        public IEnumerator AChangedLayoutStaysOutOfTheMatchWithScriptsInPlayOff()
        {
            NeedsPlayToGoOn();
            PurrSettings.instance.lowerWhilePlaying = false;
            var mover = Original(MoverScript);
            var play = InPlay(OtherChangesGoIn(MoverScript, mover.Replace(Travelled, "public int bumps;\n        " + Travelled), "bumps", Original(Handler)));
            while (play != null && play.MoveNext()) yield return play.Current;
            if (HintTests.Compiling) yield return new WaitForDomainReload();
            Ended();
        }

        [UnityTest, Timeout(900000)]
        public IEnumerator AScriptAddedFirstInPlayLeavesOtherChangesGoingIn()
        {
            NeedsPlayToGoOn();
            var play = InPlay(OtherChangesGoIn(Veteran, VeteranText, "Veteran", Original(Handler)));
            while (play != null && play.MoveNext()) yield return play.Current;
            if (HintTests.Compiling) yield return new WaitForDomainReload();
            Ended();
        }

        // `script`'s change, which lowers to `part`, waits for Play's end, and a .purr file's goes in
        IEnumerator OtherChangesGoIn(string script, string text, string part, string handler)
        {
            yield return Play();
            var lowered = File.ReadAllBytes(Path.Combine(Project, Lowered + ".purr"));
            var compiled = LastCompiled();
            Write(script, text + Unique);
            yield return LoweredAside(part);
            CollectionAssert.AreEqual(lowered, File.ReadAllBytes(Path.Combine(Project, Lowered + ".purr")), "Unity's compile lowered beside the match's");
            Write(Handler, handler.Replace(Flies, "velocity = launched.velocity * 2 }"));
            yield return Until(() => runner.buildsTaken == 1 && !PurrBuild.Building, Limit, "the match to take in a .purr file's change");
            Assert.AreEqual(0, runner.buildsStartedOver, "the match goes on");
            yield return Shot();
            Reached(3.2f, "the ball flies out at 8 for 0.4 seconds");
#if UNITY_MSBUILD_ENABLED
            // Unity 7 done with the change before it goes: the compile as Play ends is one after it, and not in its place
            yield return Until(() => LastCompiled() > compiled, Limit, "Unity's own compile in Play to have ended");
            var ended = EditorApplication.timeSinceStartup;
            yield return Until(() => EditorApplication.timeSinceStartup - ended > 2, Limit, "Unity to have written what it compiled");
#else
            Assert.AreEqual(compiled, LastCompiled(), "Unity compiles nothing in Play");
            Assert.IsFalse(PurrLiveHold.On, "no C# went in, so an editor that ends now leaves nothing to compile again");
#endif
            if (original.TryGetValue(script, out var was)) Write(script, was);
            else
            {
                // With another script changed: scripts Unity has never compiled as they are now, so none is in its cache
                Write(MoverScript, Original(MoverScript) + Unique);
                Remove(script);
            }
            Write(Handler, handler);
        }

        const string First = "Assets/AAA.prefab"; // The first of the project's prefabs and scenes, by path

        // An asset more gives those after it other numbers, which the match and its saves know them by. The match goes on
        // with each entity's own GameObject, one made after is of its own prefab, and a match saved before the asset came
        // shows the prefabs it was saved with
        [UnityTest, Timeout(900000)]
        public IEnumerator AnAssetAddedInPlayLeavesEachEntityItsPrefab()
        {
            NeedsPlayToGoOn();
            var play = InPlay(AnAssetIsAdded());
            while (play != null && play.MoveNext()) yield return play.Current;
            if (HintTests.Compiling) yield return new WaitForDomainReload();
            Ended();
        }

        IEnumerator AnAssetIsAdded()
        {
            yield return Play();
            int Number(string path) => Array.FindIndex(runner.map.assets, a => a.path == path);
            launcher.Fire(new Vector3(0, 0, 1));
            Ball ball = null;
            yield return Until(() => (ball = Object.FindAnyObjectByType<Ball>()) != null, 30, "a Ball to be made for the shot");
            Assert.IsTrue(runner.Pause(), "the match stands still with the ball in flight");
            var saved = runner.SaveCheckpoint(out var why);
            Assert.IsNotNull(saved, why);
            var number = Number(Prefab);
            var had = launcher;

            Assert.IsTrue(AssetDatabase.CopyAsset("Assets/Prefabs/Gauge.prefab", First));
            yield return Until(() => runner.buildsTaken == 1 && !PurrBuild.Building && Number(First) >= 0, Limit, "the match to take in the prefab");
            for (var i = 0; i < 5; i++) yield return Frame();
            Assert.AreEqual(0, runner.buildsStartedOver, "the match goes on");
            Assert.AreEqual(number + 1, Number(Prefab), "the ball's prefab has another number than it had");
            Assert.IsTrue(ball != null && ball.isActiveAndEnabled && ball.GetComponent<PurrEntity>().showing, "the ball in flight is the GameObject it was");
            Assert.IsTrue(had != null && had.isActiveAndEnabled && had.entity != default, "...and so is an object of the scene");
            Assert.AreEqual(1, SceneObjects.All<Ball>().Length);
            Assert.IsTrue(runner.Resume());
            yield return Shot();
            Reached(1.6f, "a ball fired after it is one");

            Assert.IsTrue(runner.LoadCheckpoint(saved, out why), why);
            yield return Until(() => (ball = Object.FindAnyObjectByType<Ball>()) != null, 30, "the saved match to show its ball");
            Assert.IsTrue(Launches(), "...and its launcher");
        }

        // What a change in Play has run, whatever this editor's user has Unity do with scripts while playing
        [Test]
        public void UnitysLastCompileOfTheGameRunsAgainAside()
        {
            const string Purr = "Identities.Game.purr";
            var unitys = Path.Combine(Project, "Library", "Purr", "csharp", Purr);
            var written = File.GetLastWriteTimeUtc(unitys);
            var compile = PurrEditorCompile.Of("Identities.Game");
            Assert.IsNotNull(compile, PurrEditorCompile.Records + " has the compile of the game's scripts");
            CollectionAssert.Contains(compile.Sources, BallScript);

            // One stopped at once, as Play's end or a load of the scripts does, leaves the project's files alone
            new PurrSideCompile(compile, "Identities.Game", CompileSeconds).Dispose();

            using var run = new PurrSideCompile(compile, "Identities.Game", CompileSeconds);
            while (!run.Over) System.Threading.Thread.Sleep(10);
            var said = new List<string>();
            Assert.AreEqual(0, run.Finish(said), string.Join("\n", said));
            foreach (var file in Directory.GetFiles(Path.GetDirectoryName(unitys), "Identities.Game.*"))
            {
                // (Unity 7's own is given the references without their code, so its key is another)
                if (file.EndsWith(Lowering.KeyEnd)) continue;
                Assert.AreEqual(File.ReadAllText(file), File.ReadAllText(Path.Combine(run.Folder, Path.GetFileName(file))), "it lowers the scripts as Unity's own compile did");
            }
            Assert.AreEqual(written, File.GetLastWriteTimeUtc(unitys), "...beside them");
            Debug.Log($"[measured] Unity's compile of the game run again aside, Unity {Application.unityVersion}: {run.Seconds:F2} s");
        }

        [Test]
        public void NewMethodsFitWhilePlayingAndUnsafeChangesWait()
        {
            const string BasePurr =
                "namespace Identities {\n" +
                "    component Ball { float age; }\n" +
                "    system Ball_Fly(mut Ball ball) { ball.age += 1; }\n" +
                "}\n";
            const string BaseFacts =
                "{\"version\":1,\"assembly\":\"Identities.Game\",\"identities\":[{\"name\":\"Identities.Ball\",\"class\":\"Identities.Ball\",\"file\":\"Assets/Game/Ball.cs\",\"line\":13,\"transform\":false,\"fields\":[{\"name\":\"age\",\"type\":\"float\",\"line\":20}],\"methods\":[{\"method\":\"Fly\",\"kind\":\"simulate\",\"line\":23}],\"commands\":[],\"shown\":[],\"views\":[],\"statics\":[]}],\"tags\":[]}";

            // Adding a [Simulate] method, helper, empty namespace, Invoke event, and changing bake-only facts all fit
            const string AddedMethodPurr =
                "namespace Identities {\n" +
                "    component Ball { float age; }\n" +
                "    system Ball_Fly(mut Ball ball) { ball.age += 1; }\n" +
                "    float Ball_Extra(float dt) { return dt; }\n" +
                "    system Ball_AgeFaster(mut Ball ball) { ball.age += Ball_Extra(1); }\n" +
                "    event Ball_Ping_Invoked { Entity target; }\n" +
                "}\n" +
                "namespace ExtraHelpers {\n" +
                "    float Scale(float x) { return x * 2; }\n" +
                "}\n";
            const string AddedMethodFacts =
                "{\"version\":1,\"assembly\":\"Identities.Game\",\"identities\":[{\"name\":\"Identities.Ball\",\"class\":\"Identities.Ball\",\"file\":\"Assets/Game/Ball.cs\",\"line\":15,\"transform\":true,\"requires\":[\"Identities.Mover\"],\"fields\":[{\"name\":\"age\",\"type\":\"float\",\"line\":22}],\"methods\":[{\"method\":\"Fly\",\"kind\":\"simulate\",\"line\":25},{\"method\":\"AgeFaster\",\"kind\":\"simulate\",\"line\":35}],\"commands\":[],\"shown\":[],\"views\":[],\"statics\":[]}],\"tags\":[\"Enemy\"]}";
            Assert.IsNull(PurrLive.CheckChange(AddedMethodPurr, AddedMethodFacts, BasePurr, BaseFacts, "Identities.Game"),
                "adding a new simulated method, helper, Invoke event, or changing bake-only facts should hot-reload in Play");

            // Adding a field still waits for Play's end
            var addedField = BaseFacts.Replace("\"fields\":[{\"name\":\"age\",\"type\":\"float\",\"line\":20}]",
                "\"fields\":[{\"name\":\"age\",\"type\":\"float\",\"line\":20},{\"name\":\"extra\",\"type\":\"int\",\"line\":21}]");
            StringAssert.Contains("Identities.Ball", PurrLive.CheckChange(BasePurr, addedField, BasePurr, BaseFacts, "Identities.Game"));

            // Adding a [View] or [Command] still waits for Play's end
            var addedView = BaseFacts.Replace("\"views\":[]", "\"views\":[{\"method\":\"Show\",\"line\":30}]");
            StringAssert.Contains("Identities.Ball", PurrLive.CheckChange(BasePurr, addedView, BasePurr, BaseFacts, "Identities.Game"));
            var addedCommand = BaseFacts.Replace("\"commands\":[]", "\"commands\":[{\"method\":\"Fire\",\"line\":30}]");
            StringAssert.Contains("Identities.Ball", PurrLive.CheckChange(BasePurr, addedCommand, BasePurr, BaseFacts, "Identities.Game"));

            // So does another input action or camera value: the loaded sampler asks for what it was compiled with
            var sampled = BaseFacts.Replace("\"tags\":[]", "\"tags\":[],\"sampler\":\"one\"");
            StringAssert.Contains("input action", PurrLive.CheckChange(BasePurr, sampled.Replace("one", "two"), BasePurr, sampled, "Identities.Game"));

            // Marking an existing plain C# method on a loaded class (Identities.Lookout.Ask) as [Simulate] waits
            const string LookoutBefore =
                "{\"version\":1,\"assembly\":\"Identities.Game\",\"identities\":[{\"name\":\"Identities.Lookout\",\"class\":\"Identities.Lookout\",\"fields\":[],\"methods\":[],\"commands\":[],\"shown\":[],\"views\":[],\"statics\":[]}]}";
            const string LookoutAfter =
                "{\"version\":1,\"assembly\":\"Identities.Game\",\"identities\":[{\"name\":\"Identities.Lookout\",\"class\":\"Identities.Lookout\",\"fields\":[],\"methods\":[{\"method\":\"Ask\",\"kind\":\"simulate\",\"line\":71}],\"commands\":[],\"shown\":[],\"views\":[],\"statics\":[]}]}";
            StringAssert.Contains("already plain C# in the loaded scripts",
                PurrLive.CheckChange(BasePurr, LookoutAfter, BasePurr, LookoutBefore, "Identities.Game"));
        }

        const string Prefab = "Assets/Prefabs/Ball.prefab";
        const string Speed = "  speed: 6\n";
        const string StoppedKey = "Identities.LiveTests.Stopped"; // The match's own count of its ticks as a Play was stopped

        // Play stopped and entered again goes on with the match where it was stopped, where a developer asked for
        // that (PurrResume, Project Settings > PurrNet Cheetah > Resume the match in the next Play): its state is
        // the one it was stopped with and its code the game's as it is then. Each thing that makes the next Play
        // start the game from its start does, and says so. Six Plays, with what a developer does between them.
        [UnityTest, Timeout(900000)]
        public IEnumerator PlayStoppedAndEnteredAgainGoesOnWithItsMatchWhereAsked()
        {
            var written = Original(Handler);
            StringAssert.Contains(Flies, written);
            var prefab = Original(Prefab);
            StringAssert.Contains(Speed, prefab);
            PurrResume.Forget();
            PurrSettings.instance.resumePlay = true;
            for (var round = 0; round < 6; round++)
            {
                var play = InPlay(Resumes(round));
                while (play != null && play.MoveNext()) yield return play.Current;
                while (EditorApplication.isCompiling) yield return null;
                if (SessionState.GetString(FailedKey, "").Length > 0 || !SessionState.GetBool(DoneKey, false)) break;
                Assert.IsFalse(Application.isPlaying, "Play ended");
                switch (round)
                {
                case 0:
                    // Saved as Play ended; then the game's code changes, as a developer stops Play to change it
                    Assert.IsTrue(PurrResume.HasSaved, PurrResume.LastSavedSaid);
                    StringAssert.StartsWith("Saved play, at tick ", PurrResume.LastSavedSaid);
                    Write(Handler, written.Replace(Flies, "velocity = launched.velocity * 2 }"));
                    break;
                case 1:
                    Assert.IsTrue(PurrResume.HasSaved, PurrResume.LastSavedSaid);
                    Write(Handler, written);
                    PurrSettings.instance.resumePlay = false; // The developer turns the option off
                    break;
                case 2:
                    Assert.IsFalse(PurrResume.HasSaved, "nothing is saved with the option off");
                    Assert.AreEqual("", PurrResume.LastSavedSaid);
                    PurrSettings.instance.resumePlay = true;
                    break;
                case 3:
                    Assert.IsTrue(PurrResume.HasSaved, PurrResume.LastSavedSaid);
                    break;
                case 4:
                    // Saved with the two scenes open; then a prefab's values change
                    Assert.IsTrue(PurrResume.HasSaved, PurrResume.LastSavedSaid);
                    Write(Prefab, prefab.Replace(Speed, "  speed: 7\n"));
                    break;
                default:
                    Write(Prefab, prefab);
                    break;
                }
            }
            PurrSettings.instance.resumePlay = false;
            PurrResume.Forget();
            if (File.ReadAllText(Path.Combine(Project, Prefab)) != prefab) Write(Prefab, prefab);
            if (!Application.isPlaying) EditorSceneManager.OpenScene(Scene, OpenSceneMode.Single);
            Ended();
        }

        IEnumerator Resumes(int round)
        {
            var stopped = SessionState.GetInt(StoppedKey, -1);
            yield return Play(round >= 4);
            dropped = false;
            var scout = lookout.GetComponent<Scout>();
            switch (round)
            {
            case 0:
                // Nothing was saved: the game from its start, which is given a state to keep
                Assert.IsFalse(PurrResume.Resumed);
                Assert.AreEqual("", PurrResume.LastSaid, "nothing is said where there was no saved match to speak of");
                scout.Count(5, 3);
                yield return Shot();
                Reached(1.6f, "a ball of the game as it is flies out at 4 for 0.4 seconds");
                yield return Until(() => lookout.counted == 3 && lookout.last.shots == 1, 30, "the match to have what it was told");
                break;
            case 1:
                // The match the last Play was stopped in: its ticks go on, its list and its count are what they
                // were, its scene is the one open (not opened in it afresh), and its code is the game's as it is now
                Assert.IsTrue(PurrResume.Resumed, PurrResume.LastSaid);
                StringAssert.Contains("resumed the last match from tick ", PurrResume.LastSaid);
                Assert.That(lookout.ticks, Is.InRange(stopped - 3, stopped + 1800), "its ticks go on from where it was stopped");
                Assert.AreEqual(3, lookout.counted, "the list is the one it was stopped with");
                Assert.AreEqual(18, lookout.countSum);
                Assert.AreEqual(1, lookout.last.shots);
                Assert.AreEqual(1, UnityEngine.SceneManagement.SceneManager.sceneCount);
                yield return Shot();
                Reached(3.2f, "the ball flies out at 8: the handler as it was changed between the two Plays");
                Assert.AreEqual(2, lookout.last.shots, "the launcher's count goes on");
                Assert.AreEqual(3, lookout.counted);
                Assert.IsFalse(dropped, "and the match plays on");
                break;
            case 2:
                // The option off: the game from its start, with nothing said, and the saved match forgotten
                Assert.IsFalse(PurrResume.Resumed);
                Assert.AreEqual("", PurrResume.LastSaid);
                Assert.IsFalse(PurrResume.HasSaved);
                Assert.Less(lookout.ticks, stopped, "a match from its start");
                Assert.AreEqual(0, lookout.counted);
                Assert.AreEqual(0, lookout.last.shots);
                break;
            case 3:
                Assert.IsFalse(PurrResume.Resumed, "nothing was saved with the option off");
                scout.Count(5, 3);
                yield return Until(() => lookout.counted == 3, 30, "the match to have what it was told");
                break;
            case 4:
                // Another scene is open beside the game's than as the saved match's Play started
                Assert.IsFalse(PurrResume.Resumed);
                StringAssert.Contains("Play started from the beginning: different scenes are open", PurrResume.LastSaid);
                Assert.IsFalse(PurrResume.HasSaved, "what can't be gone on with is forgotten");
                Assert.AreEqual(0, lookout.counted);
                scout.Count(5, 3);
                yield return Until(() => lookout.counted == 3, 30, "the match to have what it was told");
                break;
            default:
                // The same scenes, and a prefab whose values changed: the saved match was made from the one before
                Assert.IsFalse(PurrResume.Resumed);
                StringAssert.Contains("prefabs or scenes changed since the match was saved", PurrResume.LastSaid);
                Assert.AreEqual(0, lookout.counted);
                break;
            }
            SessionState.SetInt(StoppedKey, lookout.ticks);
        }
    }
}
