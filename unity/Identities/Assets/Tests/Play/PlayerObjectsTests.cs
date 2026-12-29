// A player's object by the player who owns it, in plain C#: Patron.TryGetLocal, TryGetPlayer and allPlayers, and Match's
// own of the same, beside what the match's code found with them ([Sender] Patron buyer, and Patron.allPlayers in a
// [Simulate] and in a [View]). In the Patrons scene (Assets/Editor/PatronsSetup.cs), whose Clerk makes each player one.

#if UNITY_EDITOR
using System;
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;
using PlayerID = PurrNet.PlayerID;

namespace Identities.Tests
{
    public class PlayerObjectsTests
    {
        static readonly PlayerID Me = new PlayerID(1, false), Other = new PlayerID(2, false);

        PurrRunner runner;
        Clerk clerk;

        [UnitySetUp]
        public IEnumerator PlayThePatrons()
        {
            Assert.IsFalse(Patron.TryGetLocal(out var none), "no match, so nobody's object");
            Assert.IsNull(none);
            Assert.IsEmpty(Patron.allPlayers);
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode("Assets/Scenes/Patrons.unity", new LoadSceneParameters(LoadSceneMode.Single));
            OwnRunners.Play();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsTrue(runner != null && runner.running, "the game started: Library/Purr has the build the run before this one made");
            clerk = Object.FindAnyObjectByType<Clerk>();
            yield return Until(() => Patron.TryGetLocal(out _), "this machine's Patron");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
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

        static Patron Local()
        {
            Assert.IsTrue(Patron.TryGetLocal(out var mine));
            Assert.IsTrue(Match.TryGetLocalPlayer<Patron>(out var same));
            Assert.AreSame(mine, same);
            Assert.IsTrue(mine.isOwner);
            return mine;
        }

        [UnityTest]
        public IEnumerator AButtonsCommandGetsTheObjectOfWhoClicked()
        {
            var mine = Local();
            Assert.AreEqual(1, mine.number);
            clerk.Buy(30); // A button's OnClick
            yield return Until(() => clerk.sold == 1, "the sale");
            Assert.AreEqual(70, mine.coins);
            Assert.AreSame(mine, clerk.last);
            Assert.AreEqual(0, clerk.strangers);
        }

        [UnityTest]
        public IEnumerator EachPlayersIsFoundByWhoOwnsIt()
        {
            var mine = Local();
            Assert.IsTrue(Patron.TryGetPlayer(Me, out var found));
            Assert.AreSame(mine, found);
            Assert.IsFalse(Patron.TryGetPlayer(Other, out found));
            Assert.IsNull(found);
            Assert.IsFalse(Patron.TryGetPlayer(default, out _), "no player owns nothing");
            CollectionAssert.AreEqual(new[] { mine }, Patron.allPlayers);
            Assert.AreSame(Patron.allPlayers, Match.AllPlayers<Patron>(), "the same array while it holds the same");

            clerk.Another(Other, 2);
            yield return Until(() => Patron.TryGetPlayer(Other, out found), "the other player's");
            Assert.AreEqual(2, found.number);
            Assert.AreEqual(Other, found.owner);
            CollectionAssert.AreEqual(new[] { mine, found }, Patron.allPlayers);
            yield return Until(() => clerk.patrons == 2 && clerk.seen == 2, "the match and its view to find both");
            Assert.AreEqual(1, clerk.mine, "a [View]'s own");

            // A second of this machine's: the oldest stays theirs, and each player is there once
            clerk.Another(Me, 3);
            yield return Until(() => SceneObjects.All<Patron>().Length == 3, "the second of this machine's");
            Assert.AreSame(mine, Local());
            CollectionAssert.AreEqual(new[] { mine, found }, Patron.allPlayers);
        }

        [UnityTest]
        public IEnumerator AnObjectThatChangesHandsIsItsNewOwners()
        {
            var first = Local();
            clerk.Another(Me, 3);
            yield return Until(() => SceneObjects.All<Patron>().Length == 2, "a second of this machine's");
            first.Hand(Other);
            yield return Until(() => first.owner == Other, "the first to be the other player's");
            Assert.AreEqual(3, Local().number, "the second is what this machine has left");
            Assert.IsTrue(Patron.TryGetPlayer(Other, out var theirs));
            Assert.AreSame(first, theirs);
            CollectionAssert.AreEqual(new[] { first, Local() }, Patron.allPlayers, "the oldest first");
            clerk.Buy(10);
            yield return Until(() => clerk.sold == 1, "the sale");
            Assert.AreEqual(990, Local().coins);
        }

        [UnityTest]
        public IEnumerator OneThatIsOffIsStillItsOwnersAndADestroyedOneIsNobodys()
        {
            var mine = Local();
            mine.Sleep();
            yield return Until(() => !mine.gameObject.activeSelf, "the object to be off");
            Assert.AreSame(mine, Local());
            clerk.Buy(5);
            yield return Until(() => clerk.sold == 1, "a sale to it");
            mine.Leave();
            yield return Until(() => !Patron.TryGetLocal(out _), "it to go");
            Assert.IsEmpty(Patron.allPlayers);
            clerk.Buy(5);
            yield return Until(() => clerk.strangers == 1, "a sale to nobody's object");
            Assert.AreEqual(1, clerk.sold);
        }
    }
}
#endif
