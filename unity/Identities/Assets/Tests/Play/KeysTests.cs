// The Gates scene, played in Unity (Assets/Game/Gate.cs; the scene is Unity's own bytes, made by
// Assets/Editor/GatesSetup.cs). A KeyCode field and a tag's string field set in the Inspector are read by the
// simulation as Unity reads them: purr's build met
// Gate K's K and "Respawn" in the scene and wrote them into the fields' functions, beside the ones Gate.cs declares.
// A name the project's own Input Manager adds ("Ring", ProjectSettings/InputManager.asset) is read by its bindings, in
// code and in a string field the Inspector sets.
// The test is the keyboard: it holds keys through the runner's EditInput, as a bot or a replay would. Nobody owns a
// gate, so the keys are the host's: here the only player's.
// The scene is not in Build Settings (the game starts in the Arena), so it is opened by its path, which an editor
// does and a player doesn't: these are an editor's tests.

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
    public class KeysTests
    {
        const string Scene = "Assets/Scenes/Gates.unity";

        PurrRunner runner;
        Gate k, o;
        string held; // The key the test holds, as the Input System names it; null for none

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            foreach (var gate in SceneObjects.All<Gate>())
            {
                if (gate.name == "Gate K") k = gate;
                if (gate.name == "Gate O") o = gate;
            }
            Assert.IsNotNull(k, "the Gates scene has Gate K");
            Assert.IsNotNull(o, "the Gates scene has Gate O");
            Assert.AreEqual(KeyCode.K, k.openKey, "Gate K is given K in the Inspector");
            Assert.AreEqual(KeyCode.O, o.openKey, "Gate O has the key Gate.cs declares");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            PurrIdentities.RunnerForOpenScenes();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            runner.editInput += Hold;
            yield return Until(() => Shown(k.gameObject) && Shown(o.gameObject) && k.ticks > 0 && o.ticks > 0, 30, "the match to show the gates and tick them");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null)
            {
                runner.editInput -= Hold;
                Object.Destroy(runner.gameObject);
            }
            yield return null;
        }

        void Hold(ref PurrEmbedInput input)
        {
            if (held != null) Assert.IsTrue(input.Hold(held), $"Purr's keyboard has {held}");
        }

        static bool Shown(GameObject item)
        {
            return item.TryGetComponent<PurrEntity>(out var view) && view.showing;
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

        // Holds `key` until `done`, then lets it go and waits for two ticks of both gates with nothing held
        IEnumerator Press(string key, Func<bool> done, string what)
        {
            held = key;
            yield return Until(done, 30, what);
            held = null;
            int kAt = k.ticks + 2, oAt = o.ticks + 2;
            yield return Until(() => k.ticks >= kAt && o.ticks >= oAt, 30, "two ticks with no key held");
        }

        [UnityTest]
        public IEnumerator SixSingleFramePressesWithClearSamplesOpenSixTimes()
        {
            void Tap(ref PurrEmbedInput input)
            {
                runner.editInput -= Tap;
                Assert.IsTrue(input.Hold("k"));
            }

            for (int press = 1; press <= 6; press++)
            {
                runner.editInput += Tap;
                yield return Until(() => k.opened >= press, 30, "one frame of K to open Gate K");
                int clear = k.ticks + 2;
                yield return Until(() => k.ticks >= clear, 30, "K to clear before pressing again");
                Assert.AreEqual(press, k.opened);
                Assert.AreEqual(0, o.opened);
            }
        }

        [UnityTest]
        public IEnumerator HorizontalReadsTheProjectsAlternateKeys()
        {
            yield return Press("a", () => k.steer < -0.9f, "A to steer left");
            yield return Until(() => Mathf.Abs(k.steer) < 0.01f, 30, "Horizontal to return to zero");
            yield return Press("d", () => k.steer > 0.9f, "D to steer right");
        }

        [UnityTest]
        public IEnumerator TheKeysAndTheTagsTheInspectorGivesAreTheGatesOwn()
        {
            // Gate K lets in Gate O, which Unity tags Respawn, the tag Gate K's Inspector gives it; Gate O asks for a
            // Player, which Gate K is not
            yield return Until(() => k.passing > 0, 30, "Gate K to let in Gate O, tagged Respawn");
            Assert.AreEqual(0, o.passing, "Gate K is no Player");
            // K, the key the Inspector gives Gate K, opens it and not Gate O, once for each press
            yield return Press("k", () => k.opened == 1, "K to open Gate K");
            Assert.AreEqual(0, o.opened, "K is no key of Gate O's");
            // O, the key Gate.cs declares, opens Gate O and not Gate K
            yield return Press("o", () => o.opened == 1, "O to open Gate O");
            Assert.AreEqual(1, k.opened, "O is no key of Gate K's");
            yield return Press("k", () => k.opened == 2, "K to open Gate K again");
            // P, a key no gate is given: the input sends none of it, and nothing opens
            int ticks = k.ticks + 10;
            yield return Press("p", () => k.ticks >= ticks, "ten ticks with P held");
            Assert.AreEqual(2, k.opened, "P is no key of Gate K's");
            Assert.AreEqual(1, o.opened, "P is no key of Gate O's");
        }

        [UnityTest]
        public IEnumerator TheProjectsOwnInputManagerNamesAreRead()
        {
            Assert.AreEqual("Ring", k.pushButton, "Gate K is given Ring in the Inspector");
            Assert.AreEqual("Fire1", o.pushButton, "Gate O has the name Gate.cs declares");
            // R is "Ring", a name the project's Input Manager added: both gates ring, and Gate K, whose pushButton the
            // Inspector set to it, is pushed
            yield return Press("r", () => k.rung == 1 && o.rung == 1 && k.pushed == 1, "R to ring both gates and push Gate K");
            Assert.AreEqual(0, o.pushed, "R is no button of Fire1's");
            // Left Ctrl is Fire1's, the name Gate.cs declares: Gate O is pushed, and nothing rings
            yield return Press("leftCtrl", () => o.pushed == 1, "Left Ctrl to push Gate O");
            Assert.AreEqual(1, k.pushed, "Left Ctrl is no button of Ring's");
            Assert.AreEqual(1, k.rung, "Left Ctrl doesn't ring Gate K");
            Assert.AreEqual(1, o.rung, "Left Ctrl doesn't ring Gate O");
        }
    }
}
#endif
