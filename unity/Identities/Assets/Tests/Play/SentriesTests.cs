// The Sentries scene, played in Unity (Assets/Game/Sentry.cs; the scene is Unity's own bytes, made by
// Assets/Editor/SentriesSetup.cs): a state machine in simulated C#. Each state's enter, simulate and exit run in the
// match, in order, and the state is an ordinary field that plain C# and the [View] read.
// The scene is not in Build Settings, so it is opened by its path, which an editor does and a player doesn't: these are
// an editor's tests.

#if UNITY_EDITOR
using System;
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Identities.Tests
{
    public class SentriesTests
    {
        const string Scene = "Assets/Scenes/Sentries.unity";

        PurrRunner runner;
        Sentry sentry;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            sentry = Object.FindAnyObjectByType<Sentry>();
            Assert.IsNotNull(sentry, "the Sentries scene has the Sentry");
            PurrIdentities.RunnerForOpenScenes();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => sentry.ticks > 0, 30, "the match to tick the Sentry");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        [UnityTest]
        public IEnumerator EachStateEntersSimulatesAndLeavesInTheMatch()
        {
            Assert.AreEqual(Sentry.Mode.Idle, sentry.mode, "the Sentry starts Idle");
            yield return Until(() => sentry.raised == 1, 30, "the Sentry to enter Alert in its 31st tick");
            Assert.AreEqual(0, sentry.lowered, "Alert isn't left yet");
            yield return Until(() => sentry.shots > 0, 30, "the Sentry to fire after 30 ticks of Alert");
            Assert.AreEqual(1, sentry.lowered, "leaving Alert ran its exit once, before Fire's first shot");
            yield return Until(() => sentry.raised == 2, 30, "the Sentry to go Idle after 30 shots and Alert again from its 120th tick");
            Assert.AreEqual(30, sentry.shots, "Fire shot once a tick, 30 times, and Idle shot nothing");
            Assert.AreEqual(1, sentry.lowered, "Alert entered again is left only once it is left");
        }

        [UnityTest]
        public IEnumerator TheViewReadsTheStateAsAField()
        {
            yield return Until(() => sentry.shots > 0, 30, "the Sentry to fire");
            yield return null;
            Assert.AreEqual(Sentry.Mode.Fire, sentry.shown, "the [View] copied the mode the match has");
            Assert.GreaterOrEqual(sentry.changesShown, 2, "...and saw it go Alert, then Fire");
        }

        [UnityTest]
        public IEnumerator ThisMachineHearsEachStateEnteredOnce()
        {
            yield return Until(() => sentry.raised == 2, 30, "the Sentry to enter Alert a second time");
            yield return Until(() => sentry.sirens == 2 && sentry.alertsHeard == 2, 5, "this machine to hear the second Alert");
            Assert.AreEqual(Sentry.Mode.Idle, sentry.alertFrom, "the Local handler of the mode's change is told the state it left");
            yield return Until(() => sentry.shots > 30, 30, "the Sentry to fire again");
            Assert.AreEqual(2, sentry.sirens, "the [ViewCall] from Alert's enter played once each time it was entered");
            Assert.AreEqual(2, sentry.alertsHeard, "...and the Local handler heard each Alert once");
        }
    }
}
#endif
