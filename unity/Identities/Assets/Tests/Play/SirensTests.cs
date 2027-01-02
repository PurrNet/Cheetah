// The Sirens scene, played in Unity (Assets/Game/Siren.cs, Warden.cs and SirenLight.cs; the scene is Unity's own bytes,
// made by Assets/Editor/SirensSetup.cs): the Inspector's listeners of a simulated script's UnityEvent.
// The Siren sounds in each 30th tick, `onSounded.Invoke(sounded)`.
// The Inspector wires it to the Warden's `Heard`, a simulated class's method: the build listed the pair in
// Assets/Game/PurrListeners.g.cs, Unity compiled it into Identities.Game, and the match calls it inside the tick, its
// fields the match's. The runner switched Unity's own call of it off, so the raise's shown line doesn't call it again
// here. The Inspector wires it to the SirenLight's `Flash` too, plain C#: Unity's own, called as the shown line plays.
// The Precinct spawns a Post, whose two Sirens, on its root and under it, are wired to the Warden on its root.
// The scene is not in Build Settings (the game starts in the Arena), so it is opened by its path, which an editor
// does and a player doesn't: these are an editor's tests.

#if UNITY_EDITOR
using System;
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.Events;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Identities.Tests
{
    public class SirensTests
    {
        const string Scene = "Assets/Scenes/Sirens.unity";

        PurrRunner runner;
        Siren siren;
        Warden warden;
        SirenLight light;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            siren = GameObject.Find("Siren").GetComponent<Siren>();
            warden = GameObject.Find("Warden").GetComponent<Warden>();
            light = Object.FindAnyObjectByType<SirenLight>();
            Assert.IsNotNull(siren, "the Sirens scene has the Siren");
            Assert.IsNotNull(warden, "...the Warden");
            Assert.IsNotNull(light, "...and the light");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            OwnRunners.Play();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(siren.gameObject) && siren.ticks > 0, 30, "the match to show the Siren and tick it");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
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

        // The state of the persistent call of `method` among `e`'s (Unity's own: the Inspector's listeners)
        static UnityEventCallState StateOf(UnityEventBase e, string method)
        {
            for (int i = 0; i < e.GetPersistentEventCount(); i++)
            {
                if (e.GetPersistentMethodName(i) == method) return e.GetPersistentListenerState(i);
            }
            Assert.Fail($"the event has no persistent call of {method}");
            return UnityEventCallState.Off;
        }

        [UnityTest]
        public IEnumerator TheInspectorsListenerOfASimulatedScriptRunsInTheMatchOnceAndAPlainScriptsStaysUnitys()
        {
            yield return Until(() => siren.sounded >= 3, 30, "the Siren to sound three times");
            // The Warden's Heard ran in the match, once a sound, handed the count the raise was: its fields are the
            // match's, shown in the same frame as the Siren's
            Assert.AreEqual(siren.sounded, warden.heard, "the Warden's Heard ran once for each sound, in the match");
            Assert.AreEqual(siren.sounded, warden.last, "...handed the count the raise was");
            // Unity's own call of it is off (the runner switched it off as the Siren was told its entity), and the
            // light's is as the Inspector set it: the shown line calls the light alone
            Assert.AreEqual(UnityEventCallState.Off, StateOf(siren.onSounded, nameof(Warden.Heard)), "Unity's own call of the Warden's Heard is off: the match calls it");
            Assert.AreEqual(UnityEventCallState.RuntimeOnly, StateOf(siren.onSounded, nameof(SirenLight.Flash)), "the light's call stays Unity's, as the Inspector set it");
            // The light heard each sound as its shown line played, handed the same count, once each
            yield return Until(() => light.flashed >= 3, 10, "the light to flash three times");
            Assert.AreEqual(light.flashed, light.last, "the light flashed once for each sound, in order, handed its count");
            var sounded = siren.sounded;
            yield return Until(() => siren.sounded > sounded, 10, "another sound");
            Assert.AreEqual(siren.sounded, warden.heard, "the Warden heard each sound once: in the match, not again as the shown line played");
        }

        // The Warden on the root of the Post that code spawned hears its two Sirens in the match, each sound once
        [UnityTest]
        public IEnumerator ASpawnedPrefabsRootHearsItsOwnSirens()
        {
            yield return Until(() => GameObject.Find("Post(Clone)") is GameObject shown && Shown(shown), 30, "the match to show the Post");
            var post = GameObject.Find("Post(Clone)");
            var (its, horn) = (post.GetComponent<Siren>(), post.transform.Find("Horn").GetComponent<Siren>());
            yield return Until(() => its.sounded >= 2 && horn.sounded >= 2, 30, "the Post's Sirens to sound twice each");
            Assert.AreEqual(its.sounded + horn.sounded, post.GetComponent<Warden>().heard, "the root's Warden heard each sound of both once");
            Assert.AreEqual(horn.sounded, post.GetComponent<Warden>().last, "...handed the count the raise was");
        }
    }
}
#endif
