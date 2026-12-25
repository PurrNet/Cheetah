// The Layers scene, played in Unity (Assets/Game/Layerer.cs; the scene is Unity's own bytes, made by
// Assets/Editor/LayersSetup.cs): an object's layer that simulated code sets is the GameObject's too, so a camera's
// culling mask, Unity's own queries and plain C# see the layer the match gave it. The Mover's
// code puts it on Water in its 30th tick and back on Default in its 60th; the Kept, saved on Ignore Raycast, stays there.
// A layer code outside the simulation sets stands until the match has another for the object.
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
    public class LayersTests
    {
        const string Scene = "Assets/Scenes/Layers.unity";
        const int Water = 4, IgnoreRaycast = 2, UI = 5;

        PurrRunner runner;
        Layerer mover, kept;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            foreach (var found in SceneObjects.All<Layerer>())
            {
                if (found.name == "Mover") mover = found;
                if (found.name == "Kept") kept = found;
            }
            Assert.IsNotNull(mover, "the Layers scene has the Mover");
            Assert.IsNotNull(kept, "...and the Kept");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            PurrIdentities.RunnerForOpenScenes();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(mover.gameObject) && mover.ticks > 0, 30, "the match to show the Mover and tick it");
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

        [UnityTest]
        public IEnumerator ALayerSetInCodeIsTheGameObjects()
        {
            Assert.Less(mover.ticks, mover.moveAt, "the test looks at the Mover before its code moves it");
            Assert.AreEqual(0, mover.gameObject.layer, "the Mover starts on Default, as the scene saved it");
            Assert.AreEqual(IgnoreRaycast, kept.gameObject.layer, "the Kept starts on Ignore Raycast, as the scene saved it");
            // The code reads the layer it set from the next tick; the packet that shows that is the one that has the
            // entity on Water, and the runner put the GameObject there as it showed it
            yield return Until(() => mover.seen == Water, 30, "the Mover's code to read Water");
            Assert.AreEqual(Water, mover.gameObject.layer, "the Mover's GameObject is on the layer its code set");
            Assert.AreEqual(IgnoreRaycast, kept.gameObject.layer, "the Kept's stays on its scene's layer, which its entity has");
            Assert.AreEqual(IgnoreRaycast, kept.seen, "...and its code reads it");
            // A script of the game's own puts both on UI: the match has moved neither, and its code reads what it had
            mover.gameObject.layer = kept.gameObject.layer = UI;
            var until = mover.backAt - 5;
            Assert.Less(mover.ticks, until, "the test writes them well before the Mover's code moves it back");
            yield return Until(() => mover.ticks >= until, 30, "some ticks to go by");
            Assert.Less(mover.ticks, mover.backAt, "the Mover's code has yet to move it back");
            Assert.AreEqual(UI, mover.gameObject.layer, "a layer a script set stands while the match has no other");
            Assert.AreEqual(Water, mover.seen, "...which the simulation doesn't see");
            yield return Until(() => mover.ticks > mover.backAt && mover.seen == 0, 30, "the Mover's code to read Default again");
            Assert.AreEqual(0, mover.gameObject.layer, "the Mover's GameObject is back on Default, where its code put it");
            Assert.AreEqual(UI, kept.gameObject.layer, "the Kept's stands on: its code set none");
            Assert.AreEqual(IgnoreRaycast, kept.seen);
        }
    }
}
#endif
