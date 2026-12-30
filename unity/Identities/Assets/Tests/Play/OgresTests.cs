// The Ogres scene, played in Unity (Assets/Game/Ogre.cs and OgreHud.cs; Assets/Editor/OgresSetup.cs makes the scene): the
// objects of the game's own classes that the match keeps, as plain C# reads them. Each is an object of the class it has in the
// match, filled in place with the values of the frame, so one that is kept goes on showing them until its field
// has another.
// The scene is not in Build Settings, so it is opened by its path, which an editor does and a player doesn't: these are
// an editor's tests.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Identities.Tests
{
    public class OgresTests
    {
        const string Scene = "Assets/Scenes/Ogres.unity";

        PurrRunner runner;
        Ogre ogre;
        OgreHud hud;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            ogre = Object.FindAnyObjectByType<Ogre>();
            hud = Object.FindAnyObjectByType<OgreHud>();
            Assert.IsNotNull(ogre, "the Ogres scene has the Ogre");
            Assert.IsNotNull(hud, "...and the HUD");
            OwnRunners.Play();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => ogre.ticks > 0, 30, "the match to tick the Ogre");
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
        public IEnumerator AHudReadsTheClassAndTheFieldsOfAState()
        {
            Assert.IsInstanceOf<Ogre.Calm>(ogre.temper, "the Ogre starts calm");
            yield return null;
            Assert.AreEqual("calm", hud.says, "the HUD asked the object what it says");
            ogre.Provoke(3);
            yield return Until(() => ogre.temper is Ogre.Angry, 10, "the Ogre to be angry");
            yield return null;
            var angry = (Ogre.Angry)ogre.temper;
            Assert.AreEqual(3, angry.Level, "a property only the class sets is the match's");
            Assert.AreEqual(30, angry.wants.worth, "...as is an object the state has");
            Assert.AreSame(ogre, angry.at, "...and a reference to a simulated script is the script");
            Assert.Greater(angry.Since, 0, "...and a property of its base class");
            Assert.AreEqual("angry", hud.says);
            Assert.AreEqual(3, hud.level, "`ogre.temper is Ogre.Angry angry` in a HUD");
            Assert.AreEqual(30, hud.wants);
            ogre.Forget();
            yield return Until(() => ogre.temper == null, 10, "the Ogre to feel nothing");
            yield return null;
            Assert.AreEqual(0, hud.level, "a field that is null in the match is null in the HUD");
            Assert.IsTrue(string.IsNullOrEmpty(hud.says));
        }

        [UnityTest]
        public IEnumerator AnObjectAHudKeepsShowsTheMatchUntilTheFieldHasAnother()
        {
            ogre.Provoke(1);
            yield return Until(() => ogre.temper is Ogre.Angry, 10, "the Ogre to be angry");
            var kept = (Ogre.Angry)ogre.temper;
            ogre.Provoke(1);
            yield return Until(() => kept.Level == 2, 10, "the kept object to follow the match");
            Assert.AreSame(kept, ogre.temper, "the state goes on in the object it was shown in");
            Assert.AreEqual(1, kept.Rises, "...with what its base class keeps to itself");
            ogre.Soothe();
            yield return Until(() => ogre.temper is Ogre.Calm, 10, "the Ogre to calm down");
            ogre.Provoke(7);
            yield return Until(() => ogre.temper is Ogre.Angry, 10, "the Ogre to be angry again");
            Assert.AreEqual(2, kept.Level, "one the field no longer has stays as it was");
            Assert.AreNotSame(kept, ogre.temper);
            Assert.AreEqual(7, ((Ogre.Angry)ogre.temper).Level);
        }

        [UnityTest]
        public IEnumerator ALocalHandlerIsToldTheStateBeforeAndAfter()
        {
            var heard = ogre.turns;
            ogre.Provoke(4);
            yield return Until(() => ogre.turns == heard + 1, 10, "the change to be heard");
            Assert.AreEqual("calm to angry 4", ogre.turned);
            ogre.Provoke(4);
            yield return Until(() => ogre.turns == heard + 2, 10, "the rise to be heard");
            Assert.AreEqual("angry 4 to angry 5", ogre.turned, "before and after are two objects of one class");
            ogre.Forget();
            yield return Until(() => ogre.turns == heard + 3, 10, "the end to be heard");
            Assert.AreEqual("angry 5 to nothing", ogre.turned);
        }

        [UnityTest]
        public IEnumerator EachCollectionAndAnEventHandsTheObjectsOver()
        {
            Assert.AreEqual(1, ogre.held.worth, "what is held at first");
            Assert.AreEqual("cave", ogre.den.name);
            Assert.AreEqual(2, ogre.worn.Length, "an array has its places");
            ogre.Take(100);
            ogre.Take(200);
            yield return Until(() => hud.heard == 2, 10, "the HUD to hear both");
            Assert.AreEqual(209, hud.found, "an event hands its object to plain C#");
            yield return Until(() => ogre.hoard.Count == 2, 10, "both to be shown");
            Assert.AreEqual(200, ogre.held.worth);
            Assert.AreEqual(2, ogre.perk.rank, "an object Unity saves with the scene is the match's once it runs");
            Assert.AreEqual(2, ogre.pouch.count);
            Assert.AreEqual(201, ogre.pouch.loot.worth, "an object in a struct");
            Assert.AreEqual(202, ogre.den.best.worth, "...in an object");
            CollectionAssert.AreEqual(new[] { 103, 203 }, ogre.den.kept.Select(loot => loot.worth), "...in an object's list");
            CollectionAssert.AreEqual(new[] { 104, 204 }, ogre.hoard.Select(loot => loot.worth), "...in a list");
            Assert.AreEqual(0, ogre.worn[0].worth, "...where a place never set is the match's empty one, as the match has it");
            Assert.AreEqual(205, ogre.worn[1].worth, "...in an array");
            Assert.AreEqual(106, ogre.shelf[100].worth, "...in a dictionary");
            Assert.AreEqual(206, ogre.shelf[200].worth);
            CollectionAssert.AreEqual(new[] { 107, 207 }, ogre.line.Select(loot => loot.worth), "...in a queue, the first in first");
            CollectionAssert.AreEqual(new[] { 208, 108 }, ogre.pile.Select(loot => loot.worth), "...and in a stack, the last in first");
            CollectionAssert.AreEqual(new[] { 0, 0, 0, 0, 0, 200 }, ogre.map.Cast<int>(), "a grid is a grid");
            Assert.AreEqual(200, ogre.map[1, 2]);
            Assert.AreEqual(new Ray(new Vector3(200, 0, 0), Vector3.up), ogre.looks[0], "one of Unity's own structs in an array");
            ogre.Drop();
            yield return Until(() => ogre.hoard.Count == 1, 10, "the Ogre to drop some");
            CollectionAssert.AreEqual(new[] { 204 }, ogre.hoard.Select(loot => loot.worth));
            Assert.AreEqual(207, ogre.line.Peek().worth);
            Assert.AreEqual(108, ogre.pile.Peek().worth);
        }

        [UnityTest]
        public IEnumerator AnObjectOfPlainCodesOwnIsNotWrittenOver()
        {
            ogre.Take(5);
            yield return Until(() => ogre.held.worth == 5, 10, "the Ogre to hold it");
            var own = new Loot(99);
            typeof(Ogre).GetField("held").SetValue(ogre, own); // Which plain C# is told it can't write, in so many words
            yield return Until(() => !ReferenceEquals(ogre.held, own), 10, "the match's to come back");
            Assert.AreEqual(5, ogre.held.worth);
            Assert.AreEqual(99, own.Shine, "the object plain code put there is as plain code left it");
        }

        [UnityTest]
        public IEnumerator FramesThatFillThemMakeNoGarbage()
        {
            ogre.Provoke(1);
            for (var i = 1; i <= 10; i++) ogre.Take(i);
            yield return Until(() => ogre.hoard.Count == 10, 10, "the Ogre to have ten of each");
            // The next tick fills them again, and the lists that hold what a queue, a stack and a dictionary had grow to ten then
            var filled = ogre.ticks + 3;
            yield return Until(() => ogre.ticks >= filled, 10, "the ten to be filled again");
            if (!Allocations.Find()) yield break;
            var start = new GameObject("Frame start").AddComponent<FrameStart>();
            var end = new GameObject("Frame end").AddComponent<FrameEnd>();
            for (var i = 0; i < PurrIdentities.Resting + PurrIdentities.Restless + 5; i++) yield return null;
            var held = ogre.held;
            var shone = held.Shine;
            AllocationsFound.Begin();
            Frame.Reset();
            var from = ogre.ticks;
            while (ogre.ticks < from + 30) yield return null;
            var made = Frame.Allocated;
            var apart = Frame.Apart;
            yield return AllocationsFound.Settle();
            apart += AllocationsFound.End();
            Object.Destroy(start.gameObject);
            Object.Destroy(end.gameObject);
            Allocations.Done();
            Assert.AreSame(held, ogre.held);
            Assert.Greater(held.Shine, shone, "the held object was filled with each tick's values");
            Assert.AreEqual(0, made, "frames that show the match's objects" + apart);
        }
    }
}
#endif
