// The Market scene, played in Unity (Assets/Game/Market.cs, Stall.cs and Board.cs; the two prefabs and the scene are
// Unity's own bytes, made by Assets/Editor/MarketSetup.cs). What a Unity developer fills in the Inspector as arrays,
// tags as Unity saves them and statics reach the match, and plain C# reads the match back:
//  - arrays set in the Inspector: numbers, floats, texts (an empty one among them), the rows of a [Serializable]
//    class with a prefab and an array of their own, an array emptied in the Inspector where the class declares two
//    values, a private one Unity saves, and the scene's objects, each read by the simulation's loops;
//  - a prefab in an array and one in a row of a data class: Instantiate makes each, with the prefab's own values
//    under what the line after sets;
//  - a tag: the one a prefab was saved with is its entities', a scene's own tag is over its prefab's, and a tag the
//    simulation gives an object is found by the simulation's search;
//  - statics: `Market.Instance`, which plain C# sets and reads, and `Market.Sold`, `Market.Newest` and
//    `Market.Sales`, which the simulation keeps for the match and plain C# reads as they are written (the Board's
//    Update, and these tests' own lines): the package stores the match's value into each C# static before any
//    Update, in a frame where it changed. A [View] method that copies one into a [Local] field still works, and is
//    no longer needed;
//  - the match's result, a static marked [MatchResult]: a command finishes the match, and plain C# reads the static
//    once it's over, with what the last tick changed after the line that finished it;
//  - Unity's `Input` in a [View] method, which compiles here against Unity's own class and reads this machine's
//    devices. No key can be held from a test, so only its rest is held.
// The scene is not in Build Settings (the game starts in the Arena), so it is opened by its path, which an editor
// does and a player doesn't: these are an editor's tests.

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
using DisconnectReason = PurrNet.Cheetah.DisconnectReason;
using Object = UnityEngine.Object;
using PlayerID = PurrNet.PlayerID;
using Session = PurrNet.Cheetah.Session;

namespace Identities.Tests
{
    public class MarketTests
    {
        const string Scene = "Assets/Scenes/Market.unity";

        PurrRunner runner;
        Market market;
        Board board;
        Stall corner, barrow, shed;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            market = Object.FindAnyObjectByType<Market>();
            Assert.IsNotNull(market, "the Market scene has a Market");
            board = Object.FindAnyObjectByType<Board>();
            Assert.IsNotNull(board, "the Market scene has a Board");
            corner = GameObject.Find("Corner").GetComponent<Stall>();
            barrow = GameObject.Find("Barrow").GetComponent<Stall>();
            shed = GameObject.Find("Shed").GetComponent<Stall>();
            // Before the match: what Unity itself read of the scene's file
            Assert.AreEqual("Respawn", corner.gameObject.tag, "the scene's stall has its prefab's tag in Unity");
            Assert.AreEqual("Respawn", barrow.gameObject.tag, "the scene tagged its cart, whose prefab has no tag");
            Assert.AreEqual("Untagged", shed.gameObject.tag, "the scene took the prefab's tag off this stall");
            Assert.AreEqual(11, corner.stock, "the scene's own stock over the prefab's 7");
            Assert.AreSame(market, Market.Instance, "Unity ran the market's Awake, which is plain C#: the static is C#'s own");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            OwnRunners.Play();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(market.gameObject) && Shown(corner.gameObject) && Shown(barrow.gameObject) && Shown(shed.gameObject),
                30, "the match to show the scene's market and its three stalls");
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

        // The stalls the market made, in the order it made them
        static Stall[] Made()
        {
            return SceneObjects.All<Stall>()
                .Where(stall => Shown(stall.gameObject) && stall.number > 0).OrderBy(stall => stall.number).ToArray();
        }

        // The market's three stalls shown, and five ticks after the second one made was given its tag (tick 40)
        IEnumerator AllMade()
        {
            yield return Until(() => Made().Length == 3 && market.ticks >= 45, 30, "the three stalls the market makes and its 45th tick");
        }

        [UnityTest]
        public IEnumerator ArraysSetInTheInspectorAreWhatTheSimulationLoopsOver()
        {
            yield return Until(() => market.ticks >= 3, 30, "the market's third tick");
            Assert.AreEqual(16, market.total, "int[] prices: 3, 5 and 8, which Unity writes as one run of hexadecimal");
            Assert.AreEqual(1.5f, market.heaviest, "float[] weights: 0.5 and 1.5, by `weights.Length` and an index");
            Assert.AreEqual(7, market.letters, "string[] signs: two, \"north\" and an empty one");
            Assert.AreEqual(19, market.offered, "Offer[] offers: the costs 2 and 4, and each row's own sizes, 1, 2 and 10");
            // ...and plain C# reads those rows as the match has them, each prefab the project's own
            var stall = UnityEditor.AssetDatabase.LoadAssetAtPath<Stall>("Assets/Prefabs/Stall.prefab");
            var cart = UnityEditor.AssetDatabase.LoadAssetAtPath<Stall>("Assets/Prefabs/Cart.prefab");
            CollectionAssert.AreEqual(new[] { 2, 4 }, market.offers.Select(offer => offer.cost));
            CollectionAssert.AreEqual(new[] { 1, 2, 10 }, market.offers.SelectMany(offer => offer.sizes));
            CollectionAssert.AreEqual(new[] { stall, cart }, market.offers.Select(offer => offer.prefab), "a prefab in a row");
            CollectionAssert.AreEqual(new[] { stall, cart }, market.stallPrefabs, "...and in an array");
            Assert.AreEqual(42, market.kept, "`emptied` has none of the two values its declaration gives it, and the private `hidden` has its 42");
            Assert.AreEqual(24, market.stocked, "Stall[] placed: the scene's three, 11 and 6 of their own and the prefab's 7");
            Assert.AreEqual(11, corner.stock);
            Assert.AreEqual(6, barrow.stock);
            Assert.AreEqual(7, shed.stock, "the prefab's own, which the scene left alone");
        }

        [UnityTest]
        public IEnumerator APrefabInAnArrayAndOneInADataClassAreWhatInstantiateMakes()
        {
            yield return AllMade();
            var made = Made();
            int ticks = market.ticks;
            // The first from `stallPrefabs[0]`, the second from `offers[1].prefab`, the third from `stallPrefabs[1]`:
            // the stall's prefab holds 7 and the cart's 30, and the line after Instantiate set the number alone
            int[] stock = { 7, 30, 30 };
            for (int i = 0; i < 3; i++)
            {
                var stall = made[i];
                Assert.AreEqual(i + 1, stall.number, "set on the line after Instantiate");
                Assert.AreEqual(stock[i], stall.stock, $"stall {i + 1} has its own prefab's stock");
                Assert.That(Vector3.Distance(new Vector3(i * 2, 0, 9), stall.transform.position), Is.LessThan(0.001f), "where Instantiate said");
                // Made on ticks 10, 20 and 30, and a tick older each tick since (two objects' fields read in one
                // frame may be a tick apart)
                int since = ticks - 10 * (i + 1);
                Assert.That(stall.ticks, Is.InRange(since - 1, since + 1), $"stall {i + 1} was made on tick {10 * (i + 1)}");
            }
            // What Unity shows each as is that prefab's own object, with the tag Unity saved it with
            Assert.AreEqual("Respawn", made[0].gameObject.tag);
            Assert.AreEqual("Untagged", made[2].gameObject.tag);
            // Three, and no more
            yield return Until(() => market.ticks >= ticks + 15, 30, "fifteen more ticks");
            Assert.AreEqual(3, market.made);
            Assert.AreEqual(3, Made().Length);
            Assert.AreEqual(6, SceneObjects.All<Stall>().Length, "the scene's three stalls and the three made");
        }

        [UnityTest]
        public IEnumerator ATagUnitySavedIsItsEntitysInTheMatch()
        {
            yield return AllMade();
            // `CompareTag("Respawn")` in the simulation's code, of each stall itself
            Assert.IsTrue(corner.open, "a scene's instance has its prefab's tag");
            Assert.IsTrue(barrow.open, "a tag the scene gave over a prefab that has none");
            Assert.IsFalse(shed.open, "a prefab's tag the scene took off");
            var made = Made();
            Assert.IsTrue(made[0].open, "made from the prefab Unity saved with the tag");
            Assert.IsFalse(made[1].open, "made from the prefab saved with none");
            Assert.IsFalse(made[2].open);
        }

        [UnityTest]
        public IEnumerator ATagTheSimulationGivesIsFoundByItsSearch()
        {
            // No object of the scene has the tag "Finish": the search finds none until the simulation gives it
            yield return Until(() => market.ticks >= 3, 30, "the market's third tick");
            int ticks = market.ticks, found = market.found;
            if (ticks <= 40) Assert.AreEqual(-1, found, "`GameObject.FindWithTag(\"Finish\")` is null before any stall has the tag");
            Assert.IsFalse(corner.closed);

            // The second stall made gives itself the tag on its twentieth tick, the market's fortieth
            yield return AllMade();
            var made = Made();
            Assert.AreEqual(2, market.found, "the search finds the stall the simulation tagged, and reads its number");
            Assert.IsTrue(made[1].closed, "`tag == \"Finish\"` of the stall itself, from the tick after it gave it");
            Assert.IsFalse(made[0].closed);
            Assert.IsFalse(made[2].closed);
            Assert.IsFalse(corner.closed || barrow.closed || shed.closed, "no stall of the scene was given it");
            Assert.IsFalse(made[1].open, "and it was given no other");
        }

        [UnityTest]
        public IEnumerator PlainCSharpReadsTheInstanceAndTheStaticTheSimulationKeeps()
        {
            Assert.AreSame(market, Market.Instance);
            // The simulation adds a price to `Market.Sold` with each stall it makes: 3, then 5, then 8. The Board, a
            // plain MonoBehaviour, reads the static itself in its Update, and a field of the match through
            // `Market.Instance`; the market's [View] method copies the static into a [Local] field every frame too,
            // the longer way to the same number
            yield return AllMade();
            yield return Until(() => board.sold == 16 && market.shown == 16 && board.shown == 16, 30, "the 16 sold to reach plain C#");
            Assert.AreEqual(16, Market.Sold, "the static itself, read by this assembly's own plain code");
            Assert.AreEqual(16, board.total, "a field of the match, read through the static by plain C#");
            Assert.Greater(board.frames, 0);
            // It stays: nothing is sold after the third
            int ticks = market.ticks;
            yield return Until(() => market.ticks >= ticks + 10, 30, "ten more ticks");
            Assert.AreEqual(16, market.shown);
            Assert.AreEqual(16, board.sold);
            Assert.AreEqual(16, Market.Sold);
        }

        [UnityTest]
        public IEnumerator AStaticTheSimulationKeepsIsTheMatchsValueInEveryFrameOfPlainCSharp()
        {
            // Every frame until the third stall is sold: what the Board's Update read of `Market.Sold` is what this
            // line reads of it after that Update, the match's as the frame has it, and it is one of the four sums
            // the simulation ever made of the prices 3, 5 and 8. The number of the stall last made follows it:
            // `Market.Newest` is a static the simulation sets to what its Instantiate made, and plain C# reads the
            // Stall on the GameObject that shows that entity
            var sums = new[] { 0, 3, 8, 16 };
            int frames = 0, withNewest = 0;
            yield return Until(() =>
            {
                frames++;
                Assert.AreEqual(Market.Sold, board.sold, "the Board's Update and this line read one value in a frame");
                CollectionAssert.Contains(sums, Market.Sold, "a sum the simulation made");
                Assert.AreEqual(Market.Sales.Count, board.sales, "...and one list");
                Assert.AreEqual(Market.Sales.Sum(), Market.Sold, "the list of the prices sold at and their sum are of one frame");
                var newest = Market.Newest;
                if (newest != null)
                {
                    withNewest++;
                    Assert.AreEqual(newest.number, board.newest, "...and one stall");
                    Assert.IsTrue(Shown(newest.gameObject), "the static names the Stall on the object that shows the entity");
                }
                return Market.Sold == 16 && Made().Length == 3 && board.newest == 3;
            }, 30, "the market to sell its third stall, as plain C# reads the statics");
            Assert.Greater(frames, 1);
            Assert.Greater(withNewest, 0);
            var made = Made();
            Assert.AreSame(made[2], Market.Newest, "the third stall made, by the reference the simulation set");
            Assert.AreEqual(3, board.newest);
            CollectionAssert.AreEqual(new[] { 3, 5, 8 }, Market.Sales, "a list the simulation adds to, in its order");
            Assert.AreEqual(3, board.sales);
            Assert.AreEqual(8, board.lastSale);
            // A static no plain code of the game's own assembly reads is stored once another assembly's does: this
            // line is what makes it so, said to the runtime as this assembly loaded
            Assert.AreEqual(3, Market.Stalls, "a static only another assembly's plain code reads");
            // The list is the one the class declared, filled where it is: plain C# may keep it
            var sales = Market.Sales;
            int ticks = market.ticks;
            yield return Until(() => market.ticks >= ticks + 5, 30, "five more ticks");
            Assert.AreSame(sales, Market.Sales);
        }

        [UnityTest]
        public IEnumerator AFrameThatChangesNoStaticStoresNone()
        {
            // The statics are stored from the match's singleton in a frame where it is other bytes than the last
            // stored from, and in no other: after the third sale nothing changes them, and no frame stores them
            yield return AllMade();
            yield return Until(() => board.sold == 16 && board.newest == 3, 30, "the last sale to reach plain C#");
            Assert.Greater(PurrIdentities.StaticFills(typeof(Market)), 0, "the market's statics were stored as they changed");
            Assert.AreEqual(-1, PurrIdentities.StaticFills(typeof(Stall)), "a class with no static kept has nothing stored");
            // (a frame or two more may store them once again: what the packet holds of lists is looked at last)
            yield return null;
            yield return null;
            yield return null;
            int fills = PurrIdentities.StaticFills(typeof(Market)), ticks = market.ticks, frames = board.frames;
            yield return Until(() => market.ticks >= ticks + 20, 30, "twenty more ticks");
            Assert.Greater(board.frames, frames + 2, "frames went by");
            Assert.AreEqual(fills, PurrIdentities.StaticFills(typeof(Market)), "no frame stored statics that had not changed");
            Assert.AreEqual(16, Market.Sold, "and they are the match's still");
            Assert.AreEqual(3, Market.Newest.number);
        }

        [UnityTest]
        public IEnumerator TheMatchsResultIsReadOnceTheMatchIsOver()
        {
            yield return AllMade();
            Assert.AreEqual(0, Market.takings.sold, "nothing has set the result yet");
            Assert.IsTrue(string.IsNullOrEmpty(Market.takings.said));
            var heard = new System.Collections.Generic.List<DisconnectReason>();
            Action<DisconnectReason, string> gone = (reason, _) => heard.Add(reason);
            Session.Disconnected += gone;
            try
            {
                market.Close();
                yield return Until(() => heard.Count > 0, 30, "the match to end");
                for (int i = 0; i < 5; i++) yield return null;
                CollectionAssert.AreEqual(new[] { DisconnectReason.Ended }, heard, "a finished match is over once, as ended");
            }
            finally { Session.Disconnected -= gone; }
            var takings = Market.takings;
            Assert.AreEqual(16, takings.sold);
            Assert.AreNotEqual(default(PlayerID), takings.closer, "the player whose command closed it");
            Assert.AreEqual("closed", takings.said);
            CollectionAssert.AreEqual(new[] { 3, 5, 8 }, takings.sales);
        }

        [UnityTest]
        public IEnumerator UnitysInputInAViewMethodIsThisMachinesDevices()
        {
            // `Input.GetKey(KeyCode.Space)` in the market's [View] method compiled against Unity's own `Input` and
            // `KeyCode`, and reads the devices the frame has: nobody holds a key in an editor that runs tests, so
            // the field it writes each frame stays false, through every frame of the match
            yield return AllMade();
            Assert.AreEqual(16, market.shown, "the view ran: its other line wrote what the simulation sold");
            Assert.IsFalse(market.pressed, "no key is held");
        }
    }
}
#endif
