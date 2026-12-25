// The Hatchery scene, played in Unity (Assets/Game/Hatchery.cs, Chick.cs and Beak.cs; the prefab and the scene are
// Unity's own bytes, made by Assets/Editor/HatcherySetup.cs). What the Inspector holds reaches the match, and plain
// C# reads the match back:
//  - a prefab in a field: the simulation makes three objects of it (Instantiate), each where the code said and with
//    the values set on the lines after it;
//  - a scene's object in a field: the simulation changes that object's entity through the field, and no other's;
//  - a [Flags] field: the members ticked reach the match, the simulation tests and joins them, and plain C# reads
//    the field as its enum, a member the simulation added among them. The Inspector's Everything is every member;
//  - a prefab's part that names its root: each chick's beak names its own chick, the scene's and each made one;
//  - a prefab's part that plain C# destroys, which the match still has: another is made, in the chick it was of.
// The scene is not in Build Settings (the game starts in the Arena), so it is opened by its path, which an editor
// does and a player doesn't: these are an editor's tests.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Linq;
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
    public class HatcheryTests
    {
        const string Scene = "Assets/Scenes/Hatchery.unity";
        const Wards All = Wards.Fire | Wards.Frost | Wards.Storm;

        PurrRunner runner;
        Hatchery hatchery;
        Chick first;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            hatchery = Object.FindAnyObjectByType<Hatchery>();
            Assert.IsNotNull(hatchery, "the Hatchery scene has a Hatchery");
            first = GameObject.Find("First").GetComponent<Chick>();
            // Before the match: what Unity itself read of the scene's file into the fields
            Assert.AreEqual(Wards.Fire | Wards.Storm, hatchery.wards, "the Inspector's two members, as Unity has them");
            Assert.AreEqual((Wards)(-1), hatchery.every, "the Inspector's Everything is -1 in Unity");
            Assert.AreEqual(Wards.Frost | Wards.Storm, first.wards, "the scene's chick has its own wards over the prefab's");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            PurrIdentities.RunnerForOpenScenes();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(hatchery.gameObject) && Shown(first.gameObject), 30, "the match to show the scene's hatchery and chick");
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

        // The chicks the hatchery made, in the order it made them, once the match shows all three
        static Chick[] Made()
        {
            return SceneObjects.All<Chick>()
                .Where(chick => Shown(chick.gameObject) && chick.number > 0).OrderBy(chick => chick.number).ToArray();
        }

        [UnityTest]
        public IEnumerator AFlagsFieldReachesTheMatchAndIsReadBackAsItsEnum()
        {
            yield return Until(() => hatchery.ticks >= 3, 30, "the hatchery's third tick");
            // The fields of one object are one tick's, whichever tick this frame shows
            int ticks = hatchery.ticks, storms = hatchery.storms, frosts = hatchery.frosts, hatched = hatchery.hatched;
            Wards wards = hatchery.wards;
            Assert.AreEqual(ticks, storms, "Storm was ticked in the Inspector: the simulation's HasFlag found it every tick");
            Assert.AreEqual(hatched < 3 ? Wards.Fire | Wards.Storm : All, wards, "the Inspector's two members, and Frost once the third chick is made");
            Assert.AreEqual(All, hatchery.every, "Everything is every member in the match, and plain C# reads that");
            Assert.AreEqual(Wards.Frost | Wards.Storm, first.wards, "a scene's own value of a prefab's flags field");

            // The simulation joins a member (`wards |= Wards.Frost` with the third chick, on tick 30), and plain C#
            // reads the field as its enum, with what [Flags] gives it
            yield return Until(() => hatchery.hatched == 3 && hatchery.ticks >= 40, 30, "the third chick and ten ticks after it");
            ticks = hatchery.ticks;
            frosts = hatchery.frosts;
            wards = hatchery.wards;
            Assert.AreEqual(All, wards);
            Assert.IsTrue(wards.HasFlag(Wards.Frost) && wards.HasFlag(Wards.Fire | Wards.Storm));
            Assert.AreEqual("Fire, Frost, Storm", wards.ToString());
            Assert.AreEqual(ticks - 30, frosts, "the simulation's `(wards & Wards.Frost) != 0` held from the tick after the third chick");
            Assert.AreEqual(hatchery.ticks, hatchery.storms);
        }

        [UnityTest]
        public IEnumerator APrefabInAFieldIsWhatInstantiateMakes()
        {
            // Plain C# reads the field as Unity has it: the prefab itself, which is in no scene
            Assert.IsNotNull(hatchery.chickPrefab);
            Assert.IsFalse(hatchery.chickPrefab.gameObject.scene.IsValid(), "the field is the prefab, not an object of the scene");
            yield return Until(() => Made().Length == 3 && hatchery.ticks >= 40, 30, "the three chicks the hatchery makes to be shown");
            var made = Made();
            int ticks = hatchery.ticks;
            for (int i = 0; i < 3; i++)
            {
                var chick = made[i];
                Assert.AreEqual(i + 1, chick.number, "set on the line after Instantiate");
                Assert.AreEqual(Wards.Frost | Wards.Storm, chick.wards, "the hatchery's wards without Fire and with Frost, as that line worked them out");
                Assert.That(Vector3.Distance(new Vector3((i + 1) * 2, 0, 5), chick.transform.position), Is.LessThan(0.001f), "where Instantiate said");
                Assert.AreNotSame(first, chick);
                Assert.IsNotNull(chick.GetComponentInChildren<Beak>(), "the prefab's part came with it");
                // Made on ticks 10, 20 and 30, and one tick older each tick since (two objects' fields read in one
                // frame may be a tick apart)
                int since = ticks - 10 * (i + 1);
                Assert.That(chick.age, Is.InRange(since - 1, since + 1), $"chick {i + 1} was made on tick {10 * (i + 1)}");
            }
            Assert.Greater(made[0].age, made[1].age);
            Assert.Greater(made[1].age, made[2].age);
            // Three, and no more
            yield return Until(() => hatchery.ticks >= ticks + 15, 30, "fifteen more ticks");
            Assert.AreEqual(3, hatchery.hatched);
            Assert.AreEqual(3, Made().Length);
            Assert.AreEqual(4, SceneObjects.All<Chick>().Length, "the scene's chick and the three made");
        }

        [UnityTest]
        public IEnumerator ASceneObjectInAFieldIsThatObjectsEntity()
        {
            // Plain C# reads the reference as the object it names
            Assert.AreSame(first, hatchery.first);
            yield return Until(() => Made().Length == 3 && hatchery.ticks >= 40, 30, "the three chicks the hatchery makes to be shown");
            // The simulation aged the chick the field names by a hundred on its fifth tick, and every chick ages one
            // a tick: the scene's is the hatchery's age and a hundred, and no made one got the hundred
            int ticks = hatchery.ticks, age = first.age;
            Assert.That(age, Is.InRange(ticks + 99, ticks + 101), "the scene's chick, through the hatchery's field");
            // A made chick is younger than the hatchery, however long this frame took to come
            foreach (var chick in Made()) Assert.Less(chick.age, ticks, $"chick {chick.number} was not aged through the field");
            Assert.AreEqual(0, first.number);
        }

        [UnityTest]
        public IEnumerator APrefabsPartNamesItsOwnRoot()
        {
            yield return Until(() => Made().Length == 3 && hatchery.ticks >= 40, 30, "the three chicks the hatchery makes to be shown");
            var chicks = Made().Prepend(first).ToArray();
            foreach (var chick in chicks)
            {
                var beak = chick.GetComponentInChildren<Beak>();
                Assert.IsNotNull(beak);
                Assert.IsTrue(Shown(beak.gameObject), $"chick {chick.number}'s beak is an entity of its own");
                // The field the prefab's file has as its root is this chick: the scene's by the scene's own text, each
                // made one's by its prefab's
                Assert.AreSame(chick, beak.owner, $"chick {chick.number}'s beak names its own chick");
                int pecks = beak.pecks, pecked = chick.pecked, same = beak.same;
                Assert.Greater(pecks, 0);
                // A beak pecks its owner once a tick and no other chick: the two counts are one tick apart at most,
                // being two objects' fields read in one frame
                Assert.That(pecked, Is.InRange(pecks - 1, pecks + 1), $"chick {chick.number} is pecked by its own beak alone");
                Assert.That(same, Is.InRange(pecks - 1, pecks), "the GameObject's field names the same object");
            }
            // Each was made ten ticks after the one before, so no two were pecked the same number of times
            Assert.Greater(chicks[0].pecked, chicks[1].pecked);
            Assert.Greater(chicks[1].pecked, chicks[2].pecked);
            Assert.Greater(chicks[2].pecked, chicks[3].pecked);
        }

        [UnityTest]
        public IEnumerator WhatPlainCodeDestroysOfAPrefabsIsMadeAgainAndASceneObjectIsWarnedOf()
        {
            yield return Until(() => Made().Length == 3 && hatchery.ticks >= 40, 30, "the three chicks the hatchery makes to be shown");
            var chick = Made()[1];
            for (var time = 0; time < 2; time++)
            {
                var had = chick.GetComponentInChildren<Beak>();
                var (entity, pecks) = (had.entity, had.pecks);
                Object.Destroy(had.gameObject);
                Beak beak = null;
                yield return Until(() => had == null && (beak = chick.GetComponentInChildren<Beak>()) != null && Shown(beak.gameObject), 10, "another beak");
                Assert.AreEqual(entity, beak.entity, "it shows the entity the last one did");
                Assert.AreEqual("Beak", beak.name);
                Assert.AreEqual(1, chick.transform.childCount);
                Assert.AreEqual(new Vector3(0, 0, 0.5f), beak.transform.localPosition, "where the prefab has it");
                Assert.AreSame(chick, beak.owner);
                Assert.AreSame(chick.gameObject, beak.body);
                Assert.AreSame(chick.transform, beak.GetComponent<Twig>().at, "plain code's field names this chick, not the prefab");
                Assert.AreSame(chick.gameObject, beak.GetComponent<Twig>().those[0]);
                Assert.AreSame(beak.transform, chick.GetComponent<Twig>().at, "and the chick's names the beak it has now");
                Assert.AreSame(beak.gameObject, chick.GetComponent<Twig>().those[0]);
                yield return Until(() => beak.pecks > pecks + 5, 10, "the match to go on with it");
            }
            var whole = chick.entity;
            Object.Destroy(chick.gameObject);
            yield return Until(() => chick == null && Made().Length == 3, 10, "another chick");
            Assert.AreEqual(whole, Made()[1].entity);
            Assert.AreEqual(4, SceneObjects.All<Beak>().Length, "each with its beak");

            LogAssert.Expect(LogType.Warning, new Regex("destroyed \"First/Beak\" of Assets/Scenes/Hatchery\\.unity, which the match still has"));
            var pecked = first.pecked;
            Object.Destroy(first.GetComponentInChildren<Beak>().gameObject);
            yield return Until(() => first.pecked > pecked + 10, 10, "the match to go on without showing it");
            Assert.AreEqual(3, SceneObjects.All<Beak>().Length);
        }
    }
}
#endif
