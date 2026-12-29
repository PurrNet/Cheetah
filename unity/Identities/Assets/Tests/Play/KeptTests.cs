// Everything a match can keep (DontDestroyOnLoad) or move to another scene (SceneManager.MoveGameObjectToScene) out of
// the Attic scene: a prefab the match made, as a player's is, one placed in the scene, and the scene's own object, with
// what is under each. Every case is asked twice: on the machine that was there as the scene went, which goes on with the
// same GameObject, and on one that joins after, which never had the scene. CarriedTests.cs says how that one is played.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Collections.Generic;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Identities.Tests
{
    public class KeptTests
    {
        const int Own = 1, Placed = 2, Made = 7; // The Trunks' numbers, which are where they stand too

        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator PlayTheAttic()
        {
            yield return Open("Attic", LoadSceneMode.Single);
            yield return Open("Loft", LoadSceneMode.Additive);
            yield return Open("Bells", LoadSceneMode.Additive);
            Play();
            yield return Until(() => Shown(Own) != null && Shown(Placed) != null && Keeper("Attic") != null && Keeper("Loft") != null, "the Attic's match");
            Keeper("Attic").Make(Made);
            yield return Until(() => Shown(Made) != null, "the Trunk the match makes");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static IEnumerator Open(string scene, LoadSceneMode mode)
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode($"Assets/Scenes/{scene}.unity", new LoadSceneParameters(mode));
        }

        void Play()
        {
            OwnRunners.Play();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsTrue(runner != null && runner.running, "the game started: Library/Purr has the build the run before this one made");
        }

        static IEnumerator Until(Func<bool> done, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > 10) Assert.Fail($"Waited 10 seconds for {what}");
                yield return null;
            }
        }

        // Those that show an entity of the match, off or on
        static List<T> All<T>() where T : Component
        {
            var all = new List<T>();
#if UNITY_6000_5_OR_NEWER // (which has the search with no sort mode, and says the one with it is obsolete)
            foreach (var one in Object.FindObjectsByType<T>(FindObjectsInactive.Include))
#else
            foreach (var one in Object.FindObjectsByType<T>(FindObjectsInactive.Include, FindObjectsSortMode.None))
#endif
            {
                if (one.TryGetComponent<PurrEntity>(out var view) && view.showing) all.Add(one);
            }
            return all;
        }

        static Trunk Shown(int number)
        {
            Trunk found = null;
            foreach (var one in All<Trunk>())
            {
                if (one.number != number) continue;
                Assert.IsNull(found, $"one Trunk {number} is shown");
                found = one;
            }
            return found;
        }

        static AtticKeeper Keeper(string scene) => All<AtticKeeper>().Find(one => one.gameObject.scene.name == scene);
        static bool IsOpen(string scene) => SceneManager.GetSceneByName(scene).isLoaded;

        // Ticks for what was asked to be in the match, where nothing in Unity shows it
        IEnumerator Ticks()
        {
            var keeper = Keeper("Loft");
            var from = keeper.ticks;
            yield return Until(() => keeper.ticks > from + 30, "thirty ticks");
        }

        IEnumerator CloseTheAttic()
        {
            yield return Ticks();
            Keeper("Loft").Close("Attic");
            yield return Until(() => !IsOpen("Attic"), "the Attic to go");
            yield return Ticks();
        }

        // Another machine takes the match in, with the Loft and the Bells open and nothing of the Attic
        IEnumerator JoinLate()
        {
            var bytes = runner.SaveCheckpoint(out var why);
            Assert.IsNotNull(bytes, why);
            Object.Destroy(runner.gameObject);
            yield return null;
            yield return Open("Loft", LoadSceneMode.Single);
            yield return Open("Bells", LoadSceneMode.Additive);
            yield return null;
#if UNITY_6000_5_OR_NEWER
            Assert.IsEmpty(Object.FindObjectsByType<Trunk>(FindObjectsInactive.Include), "nothing here has a Trunk");
#else
            Assert.IsEmpty(Object.FindObjectsByType<Trunk>(FindObjectsInactive.Include, FindObjectsSortMode.None), "nothing here has a Trunk");
#endif
            Play();
            yield return Until(() => Keeper("Loft") != null, "the Loft's own match");
            var ticks = Keeper("Loft").ticks;
            Assert.IsTrue(runner.LoadCheckpoint(bytes, out why), why);
            yield return Until(() => Keeper("Loft") != null && Keeper("Loft").ticks > ticks + 60, "the match it joined");
            yield return Ticks();
            Assert.IsFalse(IsOpen("Attic"), "the scene isn't loaded for what came from it");
        }

        // The Trunk is there once, whole and going on, where the match has it
        IEnumerator IsWhole(int number, string name, int under = 2)
        {
            var trunk = Shown(number);
            Assert.IsNotNull(trunk, $"the Trunk {number} is shown");
            Assert.AreEqual(name, trunk.name);
            Assert.IsNull(trunk.transform.parent);
            Assert.IsTrue(trunk.gameObject.activeInHierarchy);
            Assert.AreEqual(new Vector3(number, 0, 0), trunk.transform.position);
            Assert.AreEqual(under, trunk.transform.childCount, "what is under it is there, and its plain object");
            Assert.IsNotNull(trunk.drawerPrefab, "what it names among the project's assets is there");
            int ticks = trunk.ticks, drawn = trunk.drawer.ticks;
            Assert.AreSame(trunk.transform, trunk.drawer.transform.parent);
            Assert.IsTrue(trunk.drawer.gameObject.activeInHierarchy);
            Assert.AreEqual(new Vector3(number, 1, 0), trunk.drawer.transform.position);
            yield return Until(() => trunk.ticks > ticks + 5 && trunk.drawer.ticks > drawn + 5, "the Trunk and its Drawer to go on");
        }

        [UnityTest]
        public IEnumerator WhatIsKeptIsThereForAllAndStaysThroughTheNextScenes([Values(Own, Placed, Made)] int number)
        {
            var trunk = Shown(number);
            var name = trunk.name;
            var owner = trunk.owner;
            if (number == Made) Assert.AreNotEqual(default(PurrNet.PlayerID), owner, "it has an owner, as a player's has");
            trunk.Keep();
            yield return CloseTheAttic();
            Assert.IsTrue(trunk != null && ReferenceEquals(trunk, Shown(number)), "it goes on with the GameObject it had");
            yield return IsWhole(number, name);
            Assert.AreEqual(1, All<Trunk>().Count, "the others went with their scene");

            yield return JoinLate();
            yield return IsWhole(number, name);
            Assert.AreEqual(1, All<Trunk>().Count);
            trunk = Shown(number);
            Assert.AreEqual(owner, trunk.owner);

            Keeper("Loft").Close("Loft"); // The scene that machine came in by goes too
            yield return Until(() => !IsOpen("Loft"), "the Loft to go");
            for (var i = 0; i < 30; i++) yield return null;
            Assert.IsTrue(trunk != null && ReferenceEquals(trunk, Shown(number)), "it goes on with the GameObject made for it");
            yield return IsWhole(number, name);
            Object.Destroy(runner.gameObject);
            yield return null;
            yield return null;
            Assert.IsTrue(trunk == null || !trunk.gameObject.activeInHierarchy, "it goes with its match");
        }

        [UnityTest]
        public IEnumerator WhatIsMovedIsThereForAllAndGoesWithTheSceneItIsIn([Values(Own, Placed, Made)] int number)
        {
            var trunk = Shown(number);
            var name = trunk.name;
            trunk.MoveTo("Loft");
            yield return Until(() => trunk.gameObject.scene.name == "Loft", "it to be in the Loft");
            yield return CloseTheAttic();
            Assert.IsTrue(trunk != null && ReferenceEquals(trunk, Shown(number)), "it goes on with the GameObject it had");
            yield return IsWhole(number, name);

            yield return JoinLate();
            yield return IsWhole(number, name);
            Assert.AreEqual("Loft", Shown(number).gameObject.scene.name);
            Keeper("Loft").Close("Loft");
            yield return Until(() => !IsOpen("Loft"), "the Loft to go");
            yield return Until(() => All<Trunk>().Count == 0, "it to go with the Loft");
        }

        [UnityTest]
        public IEnumerator WhatIsNotKeptIsThereForNobody()
        {
            yield return CloseTheAttic();
            Assert.IsEmpty(All<Trunk>());
            yield return JoinLate();
            Assert.IsEmpty(All<Trunk>());
        }

        [UnityTest]
        public IEnumerator WhatWasMadeUnderItIsThereAndWhatWasDestroyedIsNot([Values(Own, Placed, Made)] int number)
        {
            var trunk = Shown(number);
            trunk.Keep();
            trunk.More();
            yield return Until(() => trunk.transform.childCount == 3, "another Drawer");
            trunk.Less();
            yield return CloseTheAttic();
            Has(number);
            yield return JoinLate();
            Has(number);

            static void Has(int number)
            {
                var trunk = Shown(number);
                Assert.IsNotNull(trunk);
                Assert.IsTrue(trunk.gameObject.activeInHierarchy);
                var drawers = All<Drawer>();
                Assert.AreEqual(1, drawers.Count);
                Assert.AreEqual(100, drawers[0].number);
                Assert.AreSame(trunk.transform, drawers[0].transform.parent);
                var on = 0;
                foreach (var one in trunk.GetComponentsInChildren<Drawer>()) on++;
                Assert.AreEqual(1, on, "the one destroyed isn't seen");
            }
        }

        [UnityTest]
        public IEnumerator WhatIsOffStaysOff([Values(Own, Placed, Made)] int number)
        {
            Shown(number).Keep();
            Shown(number).TurnOff();
            yield return CloseTheAttic();
            Assert.IsFalse(Shown(number).gameObject.activeSelf);
            yield return JoinLate();
            var trunk = Shown(number);
            Assert.IsNotNull(trunk, "the match has it, off");
            Assert.IsFalse(trunk.gameObject.activeSelf);
        }

        // An item of the scene, picked up by what is kept, whose own class says nothing of being kept
        [UnityTest]
        public IEnumerator WhatItTookFromTheSceneComesWithIt([Values(Own, Placed, Made)] int number)
        {
            var trunk = Shown(number);
            trunk.Keep();
            trunk.Take(All<Lamplet>()[0]);
            yield return Until(() => trunk.transform.childCount == 3, "the Lamplet under it");
            yield return CloseTheAttic();
            yield return Has(number);
            yield return JoinLate();
            yield return Has(number);

            static IEnumerator Has(int number)
            {
                var lamplets = All<Lamplet>();
                Assert.AreEqual(1, lamplets.Count, "the Lamplet is shown");
                Assert.AreSame(Shown(number).transform, lamplets[0].transform.parent);
                Assert.IsTrue(lamplets[0].gameObject.activeInHierarchy);
                Assert.AreEqual(new Vector3(0, 5, 0), lamplets[0].transform.position);
                var ticks = lamplets[0].ticks;
                yield return Until(() => lamplets[0].ticks > ticks + 5, "it to go on");
            }
        }

        [UnityTest]
        public IEnumerator SeveralAreKeptTogether()
        {
            var made = Shown(Made).name;
            foreach (var number in new[] { Own, Placed, Made }) Shown(number).Keep();
            yield return CloseTheAttic();
            for (var joined = 0; joined < 2; joined++)
            {
                if (joined == 1) yield return JoinLate();
                yield return IsWhole(Own, "Own");
                yield return IsWhole(Placed, "Placed");
                yield return IsWhole(Made, made);
                Assert.AreEqual(3, All<Trunk>().Count);
            }
        }
    }
}
#endif
