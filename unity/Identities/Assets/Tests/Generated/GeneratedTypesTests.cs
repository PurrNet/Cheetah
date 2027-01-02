// dev.purrnet.cheetah.generated's own types from a script, in a match of the Arena scene (Assets/Game/Notebooks.purr):
// a local singleton of the game's .purr written whole as its data struct, its text and list among its fields; a local
// entity its view spawns, shown through a view rule the script adds to the runner; and a command holding a list, sent
// as its class. An assembly of its own that references the generated one, compiled only once purr wrote it
// (versionDefines: a first build's compile has no such package yet, and an error there would stop the build).

using System.Collections;
using System.Collections.Generic;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Authoring = PurrNet.Cheetah.Authoring;
using Game = PurrNet.Cheetah.Game;
using Object = UnityEngine.Object;

namespace Identities.Tests.Generated
{
    public class GeneratedTypesTests
    {
        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return SceneManager.LoadSceneAsync("Assets/Scenes/Arena.unity", LoadSceneMode.Single);
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            runner = new GameObject("Purr").AddComponent<PurrRunner>();
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            runner.Request(PurrRequest.Start);
            yield return Until(() => runner.Get<Game.Notebook>().heard == 1, 30, "the Notebook's view to answer a notebook nothing wrote");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static IEnumerator Until(System.Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        // Written whole from what was got, it is the simulation's own local singleton: the view reads it there and
        // answers, and it reads back as written, its text and list too
        [UnityTest]
        public IEnumerator ADataStructOfTheGamesPurrIsWrittenWithItsTextAndList()
        {
            var notebook = runner.Get<Game.Notebook>();
            Assert.AreEqual(0, notebook.put, "nothing wrote it yet");
            Assert.IsEmpty(notebook.note ?? "");
            Assert.AreEqual(0, notebook.steps?.Count ?? 0);
            notebook.put = 3;
            notebook.note = "four";
            notebook.steps = new List<int> { 1, 2 };
            Assert.IsTrue(runner.Set(notebook), "a local singleton of the game's .purr is written through the runner");
            yield return Until(() => runner.Get<Game.Notebook>().heard == 1 + 3 + 400 + 30000, 10, "the view to answer what the script wrote");
            var read = runner.Get<Game.Notebook>();
            Assert.AreEqual(3, read.put);
            Assert.AreEqual("four", read.note, "its text reads back as written");
            CollectionAssert.AreEqual(new[] { 1, 2 }, read.steps, "...and its list");

            // ...and written again from what was got: the list grown, the text emptied
            read.steps.Add(10);
            read.note = "";
            Assert.IsTrue(runner.Set(read));
            yield return Until(() => runner.Get<Game.Notebook>().heard == 1 + 3 + 130000, 10, "the view to answer the list grown and the text emptied");
            CollectionAssert.AreEqual(new[] { 1, 2, 10 }, runner.Get<Game.Notebook>().steps);
            Assert.IsEmpty(runner.Get<Game.Notebook>().note ?? "");
        }

        // A view rule added to the runner in Play shows the local entities with its component: the view spawns two
        // Glints when the script asks, each gets a GameObject of the rule's, where its Transform puts it, and its
        // component reads as the data struct and is written whole through its PurrEntity
        [UnityTest]
        public IEnumerator ALocalEntityIsShownThroughAViewRuleThatNamesItsComponent()
        {
            var shape = new GameObject("Glint's shape");
            shape.transform.position = new Vector3(0, -500, 0);
            var rule = new PurrViewRule { match = "Glint", prefab = shape };
            runner.views.Add(rule);
            try
            {
                var notebook = runner.Get<Game.Notebook>();
                notebook.glints = 2;
                Assert.IsTrue(runner.Set(notebook));
                yield return Until(() => runner.Get<Game.Notebook>().lit == 2, 10, "the view to spawn two glints");
                GameObject last = null;
                yield return Until(() => (last = runner.GameObjectOf(runner.Get<Game.Notebook>().glint)) != null, 10, "the last glint's GameObject, made by the rule");
                var view = last.GetComponent<PurrEntity>();
                Assert.IsNotNull(view, "it shows its entity");
                Assert.IsTrue(view.showing);
                Assert.IsTrue(view.local, "...a local entity");
                Assert.AreNotSame(shape, last, "the rule's GameObject is copied for it");
                Assert.AreEqual(14, view.Get<Game.Glint>().level, "its component reads as the data struct");
                Assert.AreEqual(new Vector3(2, 40, 0), last.transform.position, "...where its Transform puts it");
                var shown = 0;
                // (This assembly has no game beside it, so not its SceneObjects: Unity 6000.5 has the search with no
                // sort mode and says the one with it is obsolete, and the editors before it have that one alone)
#if UNITY_6000_5_OR_NEWER
                var entities = Object.FindObjectsByType<PurrEntity>();
#else
                var entities = Object.FindObjectsByType<PurrEntity>(FindObjectsSortMode.None);
#endif
                foreach (var each in entities)
                {
                    if (each.showing && each.local && each.TryGet<Game.Glint>(out _)) shown++;
                }
                Assert.AreEqual(2, shown, "both glints are shown");

                Assert.IsTrue(view.Set(new Game.Glint { level = 99 }), "a local entity's component is written whole");
                yield return Until(() => view.Get<Game.Glint>().level == 99, 10, "the written level to read back");
            }
            finally
            {
                runner.views.Remove(rule);
                Object.Destroy(shape);
            }
        }

        // A command holding a list, sent from plain C# as its class: the match's handler gets the list whole, an empty
        // one, and one of a hundred
        [UnityTest]
        public IEnumerator ACommandHoldingAListIsSentFromCSharpAsItsClass()
        {
            var before = runner.Get<Game.Stashed>();
            Assert.IsTrue(runner.Send(new Authoring.Stash { steps = new List<int> { 4, 5, 6 } }), "a command of the running build's, in a match");
            yield return Until(() => runner.Get<Game.Stashed>().calls == before.calls + 1, 10, "the match to run the command");
            Assert.AreEqual(3, runner.Get<Game.Stashed>().count, "the list came whole");
            Assert.AreEqual(before.sum + 15, runner.Get<Game.Stashed>().sum);

            Assert.IsTrue(runner.Send(new Authoring.Stash()), "...and one with its list left empty");
            yield return Until(() => runner.Get<Game.Stashed>().calls == before.calls + 2, 10, "the match to run the empty one");
            Assert.AreEqual(0, runner.Get<Game.Stashed>().count);

            var hundred = new List<int>();
            for (var i = 0; i < 100; i++) hundred.Add(i);
            Assert.IsTrue(runner.Send(new Authoring.Stash { steps = hundred }));
            yield return Until(() => runner.Get<Game.Stashed>().calls == before.calls + 3, 10, "the match to run the one of a hundred");
            Assert.AreEqual(100, runner.Get<Game.Stashed>().count);
            Assert.AreEqual(before.sum + 15 + 4950, runner.Get<Game.Stashed>().sum);
        }

        // What Assets/Game/Knots.purr declares, as the game's own C# would: a class, so two names can be one object
        static class Own
        {
            internal sealed class Knot
            {
                public int value;
                public List<Knot> ties;
            }

            internal sealed class Bead
            {
                public int value;
                public Bead next;
            }

            internal struct Necklace
            {
                public Bead head, tail, far, some;
                public int ticks;
            }

            [PurrNet.Cheetah.Local]
            internal struct Lent
            {
                public Bead head;
                public int heard;
            }

            internal struct Tangle
            {
                public List<Knot> knots;
                public Knot far;
                public int ticks;
            }

            [PurrNet.Cheetah.Local]
            internal struct Tied
            {
                public List<Knot> knots;
                public int heard;
            }
        }

        // A list of the match's that holds itself is one list to a script too, each frame as the match has it, and one
        // under another is read to its end, far deeper than a call in a call goes: as the generated package's types...
        [UnityTest]
        public IEnumerator AListOfTheMatchThatHoldsItselfIsOneList()
        {
            yield return Until(() => runner.Get<Game.Tangle>().ticks > 0, 10, "the match to tie its knots");
            for (var frame = 0; frame < 20; frame++)
            {
                var tangle = runner.Get<Game.Tangle>();
                Assert.AreEqual(3, tangle.knots.Count);
                Assert.AreEqual(new[] { 0, tangle.ticks, 2 }, new[] { tangle.knots[0].value, tangle.knots[1].value, tangle.knots[2].value });
                for (var i = 0; i < 3; i++) Assert.AreSame(tangle.knots, tangle.knots[i].ties, "its ties are the list it is in");

                var deep = 0;
                var at = tangle.far;
                while (at.ties != null && at.ties.Count > 0)
                {
                    at = at.ties[0];
                    Assert.AreEqual(++deep, at.value);
                }
                Assert.AreEqual(20000, deep);
                yield return null;
            }
        }

        // ...and as a class of the game's own C#
        [UnityTest]
        public IEnumerator AListOfTheMatchThatHoldsItselfIsOneListOfAClassToo()
        {
            yield return Until(() => runner.Get<Own.Tangle>().ticks > 0, 10, "the match to tie its knots");
            for (var frame = 0; frame < 20; frame++)
            {
                var tangle = runner.Get<Own.Tangle>();
                Assert.AreEqual(3, tangle.knots.Count);
                Assert.AreEqual(new[] { 0, tangle.ticks, 2 }, new[] { tangle.knots[0].value, tangle.knots[1].value, tangle.knots[2].value });
                for (var i = 0; i < 3; i++) Assert.AreSame(tangle.knots, tangle.knots[i].ties, "its ties are the list it is in");

                var deep = 0;
                var at = tangle.far;
                while (at.ties.Count > 0)
                {
                    at = at.ties[0];
                    Assert.AreEqual(++deep, at.value);
                }
                Assert.AreEqual(20000, deep);
                yield return null;
            }
        }

        // An object with its own kind in it, and no list between, is one object in all a value has, or null...
        [UnityTest]
        public IEnumerator AnObjectWithItsOwnKindInItIsOneObject()
        {
            yield return Until(() => runner.Get<Own.Necklace>().ticks > 0, 10, "the match to string its beads");
            var none = 0;
            for (var frame = 0; frame < 40 || none == 0; frame++)
            {
                var necklace = runner.Get<Own.Necklace>();
                var (first, second, third) = (necklace.head, necklace.head.next, necklace.head.next.next);
                Assert.AreEqual(new[] { necklace.ticks, 2, 3 }, new[] { first.value, second.value, third.value });
                Assert.AreSame(first, third.next, "the last has the first");
                Assert.AreSame(necklace.tail, third, "the third is there by another field too");
                Assert.AreEqual(necklace.ticks % 2 == 0 ? (int?)null : necklace.ticks, necklace.some?.value);
                if (necklace.some == null) none++;
                else Assert.IsNull(necklace.some.next);

                var deep = 0;
                var at = necklace.far;
                for (; at.next != null; at = at.next) Assert.AreEqual(++deep, at.next.value);
                Assert.AreEqual(20000, deep);
                yield return null;
            }
        }

        // ...which the generated package's types, all structs, have as a list of one or none
        [UnityTest]
        public IEnumerator AnObjectWithItsOwnKindInItIsAListOfOneToTheGeneratedTypes()
        {
            yield return Until(() => runner.Get<Game.Necklace>().ticks > 0, 10, "the match to string its beads");
            for (var frame = 0; frame < 20; frame++)
            {
                var necklace = runner.Get<Game.Necklace>();
                var second = necklace.head[0].next;
                Assert.AreEqual(new[] { necklace.ticks, 2, 3 }, new[] { necklace.head[0].value, second[0].value, second[0].next[0].value });
                Assert.AreSame(necklace.head, second[0].next[0].next, "the last has the first");
                Assert.AreSame(necklace.tail, second[0].next);
                Assert.AreEqual(necklace.ticks % 2, necklace.some.Count);
                yield return null;
            }
        }

        // ...and given by a script it's taken, where it doesn't come back to itself
        [UnityTest]
        public IEnumerator AnObjectWithItsOwnKindInItIsGivenByAScript()
        {
            yield return Until(() => runner.Get<Own.Lent>().heard == 1, 10, "the view to answer no beads");
            var lent = runner.Get<Own.Lent>();
            Assert.IsNull(lent.head);
            lent.head = new Own.Bead { value = 1 };
            lent.head.next = new Own.Bead { value = 2, next = lent.head };
            LogAssert.Expect(LogType.Error, "Purr: Lent wasn't set: a Bead in `head` holds itself, or goes too deep. Set it in a [Simulate] method.");
            Assert.IsFalse(runner.Set(lent));
            yield return null;
            yield return null;
            Assert.AreEqual(1, runner.Get<Own.Lent>().heard, "nothing of it was written");

            lent.head.next.next = new Own.Bead { value = 30 };
            Assert.IsTrue(runner.Set(lent), "...and the next value is taken");
            yield return Until(() => runner.Get<Own.Lent>().heard == 1 + 1 + 2 + 30, 10, "the view to answer three beads");
            Assert.AreEqual(30, runner.Get<Own.Lent>().head.next.next.value);

            lent.head = null;
            Assert.IsTrue(runner.Set(lent));
            yield return Until(() => runner.Get<Own.Lent>().heard == 1, 10, "the view to answer no beads again");
            Assert.IsNull(runner.Get<Own.Lent>().head);
        }

        // A script can't give the match a list that holds itself: nothing of the value is written, and the Console says
        // why, and which field of a struct of the game's own. One that has the same list twice is taken
        [UnityTest]
        public IEnumerator AListThatHoldsItselfIsRefusedWhereAScriptGivesIt()
        {
            yield return Until(() => runner.Get<Game.Tied>().heard == 1, 10, "the view to answer no knots");
            var knots = new List<Game.Knot> { default };
            knots[0] = new Game.Knot { value = 1, ties = knots };
            var tied = runner.Get<Game.Tied>();
            tied.knots = knots;
            LogAssert.Expect(LogType.Error, "Purr: Tied wasn't set: a List<Knot> in it holds itself, or goes too deep. Set it in a [Simulate] method.");
            Assert.IsFalse(runner.Set(tied));

            var mine = runner.Get<Own.Tied>();
            mine.knots = new List<Own.Knot> { new Own.Knot { value = 1 } };
            mine.knots[0].ties = mine.knots;
            LogAssert.Expect(LogType.Error, "Purr: Tied wasn't set: a List<Knot> in `knots` holds itself, or goes too deep. Set it in a [Simulate] method.");
            Assert.IsFalse(runner.Set(mine));
            yield return null;
            yield return null;
            Assert.AreEqual(1, runner.Get<Game.Tied>().heard, "nothing of either was written");

            var ties = new List<Game.Knot> { new Game.Knot { value = 9 }, new Game.Knot { value = 9 } };
            tied.knots = new List<Game.Knot> { new Game.Knot { value = 2, ties = ties }, new Game.Knot { value = 3, ties = ties } };
            Assert.IsTrue(runner.Set(tied), "...and the next value is taken");
            yield return Until(() => runner.Get<Game.Tied>().heard == 1 + 2 + 3 + 400, 10, "the view to answer two knots of two ties each");
            Assert.AreEqual(9, runner.Get<Game.Tied>().knots[1].ties[1].value);

            var own = new List<Own.Knot> { new Own.Knot { value = 8 } };
            mine.knots = new List<Own.Knot> { new Own.Knot { value = 4, ties = own }, new Own.Knot { value = 5, ties = own } };
            Assert.IsTrue(runner.Set(mine));
            yield return Until(() => runner.Get<Own.Tied>().heard == 1 + 4 + 5 + 200, 10, "the view to answer two knots of a tie each");
            Assert.AreEqual(8, runner.Get<Own.Tied>().knots[1].ties[0].value);
        }
    }
}
