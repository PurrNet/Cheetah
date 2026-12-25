// The Strays scene, played in Unity (Assets/Game/Stray.cs; the scene is Unity's own bytes, made by
// Assets/Editor/StraysSetup.cs): a reference used without a test first, where it names nothing. Unity would throw a
// NullReferenceException there; the match goes on, with zeros for a read and nothing done for a
// change, and Unity's Console has the line as an error, once, with the C# line under it as a link.
// A line that tested the reference first says nothing.
// The scene is not in Build Settings (the game starts in the Arena), so it is opened by its path, which an editor
// does and a player doesn't: these are an editor's tests. A line is said once for as long as the game's library is
// loaded, so the class has one test.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.IO;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Identities.Tests
{
    public class StraysTests
    {
        const string Scene = "Assets/Scenes/Strays.unity";
        const string Source = "Assets/Game/Stray.cs";

        PurrRunner runner;
        Stray stray;
        Fading fading;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            stray = Object.FindAnyObjectByType<Stray>();
            fading = Object.FindAnyObjectByType<Fading>();
            Assert.IsNotNull(stray, "the Strays scene has the Stray");
            Assert.IsNotNull(fading, "...and the Fading");
            Assert.AreSame(fading, stray.target, "the scene set the Stray's target");
            Assert.IsNull(stray.nobody, "...and left nobody unset");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            // Others of the project's classes read Camera.main, and the Console says so of a scene with none
            new GameObject("Camera", typeof(Camera)).tag = "MainCamera";
            PurrIdentities.RunnerForOpenScenes();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        // Waits for `done`, by the clock
        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        // The line of Stray.cs that has `text`, from 1
        static int LineOf(string text)
        {
            var at = Array.FindIndex(File.ReadAllLines(Source), line => line.Contains(text));
            Assert.GreaterOrEqual(at, 0, $"{Source} has {text}");
            return at + 1;
        }

        // The Console's error of the line of Stray.cs that has `code`: the text purrc wrote, and under it
        // the link to that line
        static Regex Said(string code, string reference, string what)
        {
            var line = LineOf(code);
            var file = Regex.Escape(Source);
            return new Regex("^" + Regex.Escape($"'{reference}' names no Fading here: it was never set, it was spawned this tick (it is there once the tick ends), its object was destroyed, or it lost that component, so {what}.")
                + ".*\n\\(at <a href=\"" + file + "\" line=\"" + line + "\">" + file + ":" + line + "</a>\\)$");
        }

        [UnityTest]
        public IEnumerator AReferenceUsedUntestedThatNamesNothingIsAnErrorOnceAndTheMatchGoesOn()
        {
            // `nobody` was never set: its change is said from the first tick. `target` names the Fading until it
            // destroys itself half a second in, and its read is said from then
            LogAssert.Expect(LogType.Error, Said("nobody.hits += 1;", "nobody", "this change did nothing"));
            LogAssert.Expect(LogType.Error, Said("read = target.hits;", "target", "this read gave zeros"));

            yield return Until(() => stray.ticks > 0, 30, "the match to tick the Stray");
            Assert.AreEqual(3, stray.read, "while the Fading is there, the read is its hits");
            Assert.AreEqual(3, stray.quiet, "...and so is the tested one's");
            Assert.AreEqual(-1, stray.guarded, "`nobody?.hits ?? -1` is -1, and says nothing");

            yield return Until(() => fading == null || !fading.gameObject.activeInHierarchy, 30, "the Fading to destroy itself");
            var gone = stray.ticks;
            // Many ticks more: each line is said once, not each tick
            yield return Until(() => stray.ticks >= gone + 30, 30, "thirty more ticks");
            Assert.AreEqual(3, stray.quiet, "the tested read was not run once the Fading was gone");
            Assert.AreEqual(-1, stray.guarded);
            Assert.AreEqual(0, stray.read, "the untested read gave zeros, and the match went on");
            LogAssert.NoUnexpectedReceived();
        }
    }
}
#endif
