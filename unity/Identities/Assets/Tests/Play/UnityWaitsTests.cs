// How long Unity's own coroutines wait, and what one that stops itself still does, with no match in the test: plain
// MonoBehaviours that Unity runs, each fact one the lowering of a simulated class's coroutines takes as its measure.
// A loop goes round `Most` times at most, so one that never leaves the frame ends too.

using System;
using System.Collections;
using System.Collections.Generic;
using NUnit.Framework;
using UnityEngine;
using UnityEngine.TestTools;

namespace Identities.Tests
{
    public class Waiting : MonoBehaviour
    {
        public const int Most = 60;

        public readonly List<int> rounds = new List<int>(); // The frame each round came in
        public readonly List<int> asked = new List<int>();  // ...and each time a test was asked
        public readonly List<string> said = new List<string>();
        [NonSerialized] public Coroutine outer, held, ended;
        public int begun;
        public bool ready;

        public void Say(string what) => said.Add(what + "@" + (Time.frameCount - begun));

        public IEnumerator Loop(Func<object> wait)
        {
            while (rounds.Count < Most)
            {
                yield return wait();
                rounds.Add(Time.frameCount - begun);
            }
        }

        public IEnumerator Nothing()
        {
            yield break;
        }

        public IEnumerator OneFrame()
        {
            yield return null;
        }

        public IEnumerator NothingInside()
        {
            yield return Nothing();
        }

        public bool Ask(bool answer)
        {
            asked.Add(Time.frameCount - begun);
            return answer;
        }

        public IEnumerator Once(Func<object> wait)
        {
            Say("begun");
            yield return wait();
            Say("on");
        }

        // ---- Stopping itself ----

        public IEnumerator StopsItself()
        {
            yield return null;
            Say("before");
            StopCoroutine(outer);
            Say("after");
            yield return null;
            Say("lost");
        }

        // ...and the first thing it waits for after is another coroutine
        public IEnumerator StopsItselfThenRuns()
        {
            yield return null;
            StopCoroutine(outer);
            Say("after");
            yield return Two("inner");
            Say("lost");
        }

        public IEnumerator Two(string who)
        {
            Say(who + " 1");
            yield return null;
            Say(who + " 2");
            yield return null;
            Say(who + " 3");
        }

        public IEnumerator Outer(Func<IEnumerator> inner)
        {
            Say("outer");
            yield return inner();
            Say("outer goes on");
        }

        public IEnumerator Middle(Func<IEnumerator> inner)
        {
            yield return inner();
            Say("middle goes on");
            yield return null;
            Say("middle ends");
        }

        public IEnumerator Stops(Action stop)
        {
            yield return null;
            stop();
            Say("inner after");
            yield return null;
            Say("inner on");
            yield return null;
            Say("inner ends");
        }

        public IEnumerator OuterStarted(Func<IEnumerator> inner)
        {
            Say("outer");
            yield return StartCoroutine(inner());
            Say("outer goes on");
        }

        public IEnumerator Holder(Func<IEnumerator> inner)
        {
            held = StartCoroutine(inner());
            yield return held;
            Say("holder goes on");
        }

        public IEnumerator Named()
        {
            Say("outer");
            yield return Stops(() => StopCoroutine(nameof(Named)));
            Say("outer goes on");
        }
    }

    public class UnityWaitsTests
    {
        GameObject made;

        [TearDown]
        public void Clean()
        {
            if (made != null) UnityEngine.Object.Destroy(made);
            made = null;
        }

        Waiting Made()
        {
            if (made != null) UnityEngine.Object.Destroy(made);
            made = new GameObject("Waiting");
            var w = made.AddComponent<Waiting>();
            w.begun = Time.frameCount;
            return w;
        }

        static IEnumerator Frames(int n)
        {
            for (int i = 0; i < n; i++) yield return null;
        }

        static void Measured(string what, string got) =>
            Debug.Log("[measured] " + what + ", Unity " + Application.unityVersion + ": " + got);

        // A loop's rounds take a frame each, whatever it waits for
        IEnumerator Round(string what, Func<Waiting, object> wait)
        {
            var w = Made();
            w.ended = w.StartCoroutine(w.Nothing());
            w.StartCoroutine(w.Loop(() => wait(w)));
            int inside = w.rounds.Count;
            yield return Frames(20);
            Measured("a loop of `yield return " + what + "`", inside + " rounds inside StartCoroutine, " + w.rounds.Count + " after 20 frames, in frames " + string.Join(" ", w.rounds));
            Assert.AreEqual(0, inside, what);
            Assert.That(w.rounds.Count, Is.InRange(19, 21), what);
            CollectionAssert.AllItemsAreUnique(w.rounds, what);
        }

        [UnityTest] public IEnumerator ALoopOfNull() { yield return Round("null", w => null); }
        [UnityTest] public IEnumerator ALoopOfAWaitUntilAlreadySo() { yield return Round("new WaitUntil(() => true)", w => new WaitUntil(() => true)); }
        [UnityTest] public IEnumerator ALoopOfAWaitWhileNoLongerSo() { yield return Round("new WaitWhile(() => false)", w => new WaitWhile(() => false)); }
        [UnityTest] public IEnumerator ALoopOfNoSeconds() { yield return Round("new WaitForSeconds(0)", w => new WaitForSeconds(0)); }
        [UnityTest] public IEnumerator ALoopOfNoRealSeconds() { yield return Round("new WaitForSecondsRealtime(0)", w => new WaitForSecondsRealtime(0)); }
        [UnityTest] public IEnumerator ALoopOfACoroutineThatEndsAtOnce() { yield return Round("Nothing()", w => w.Nothing()); }
        [UnityTest] public IEnumerator ALoopOfACoroutineWhoseCoroutineEndsAtOnce() { yield return Round("NothingInside()", w => w.NothingInside()); }
        [UnityTest] public IEnumerator ALoopOfACoroutineOfAFrame() { yield return Round("OneFrame()", w => w.OneFrame()); }
        [UnityTest] public IEnumerator ALoopOfAStartedCoroutineThatEndsAtOnce() { yield return Round("StartCoroutine(Nothing())", w => w.StartCoroutine(w.Nothing())); }
        [UnityTest] public IEnumerator ALoopOfAStartedCoroutineOfAFrame() { yield return Round("StartCoroutine(OneFrame())", w => w.StartCoroutine(w.OneFrame())); }
        [UnityTest] public IEnumerator ALoopOfACoroutineThatEnded() { yield return Round("ended", w => w.ended); }

        // A test is asked as it's yielded: where it's so already, the coroutine goes on a frame later and isn't asked again.
        // Else it's asked in every frame, and the coroutine goes on in the one that says so
        [UnityTest]
        public IEnumerator WhenATestIsAsked()
        {
            var w = Made();
            w.StartCoroutine(w.Once(() => new WaitUntil(() => w.Ask(w.ready))));
            string first = string.Join(" ", w.asked);
            yield return Frames(3);
            w.ready = true;
            yield return Frames(3);
            Measured("a WaitUntil that is so after 3 frames", "asked inside the start in " + first + ", then in " + string.Join(" ", w.asked) + "; " + string.Join(", ", w.said));
            Assert.AreEqual("0", first);
            int on = w.asked[w.asked.Count - 1];
            Assert.That(on, Is.InRange(3, 4));
            CollectionAssert.AreEqual(System.Linq.Enumerable.Range(0, on + 1), w.asked);
            CollectionAssert.AreEqual(new[] { "begun@0", "on@" + on }, w.said);

            w = Made();
            w.ready = true;
            w.StartCoroutine(w.Once(() => new WaitUntil(() => w.Ask(w.ready))));
            first = string.Join(" ", w.asked);
            w.ready = false; // ...so at the yield, and no longer a frame later
            yield return Frames(3);
            string held = string.Join(", ", w.said);
            w.ready = true;
            yield return Frames(3);
            Measured("a WaitUntil that is so as it's yielded and not a frame later", "asked inside the start in " + first + ", then in " + string.Join(" ", w.asked) + "; after 3 frames " + held + "; at last " + string.Join(", ", w.said));
            CollectionAssert.AreEqual(new[] { 0 }, w.asked);
            CollectionAssert.AreEqual(new[] { "begun@0", "on@1" }, w.said);
        }

        // One wait for another coroutine is over in the frame that one ends in, and a frame later at the soonest
        [UnityTest]
        public IEnumerator WhenAWaitForAnotherIsOver()
        {
            foreach (var (what, wait) in new (string, Func<Waiting, object>)[]
            {
                ("Nothing()", x => x.Nothing()), ("NothingInside()", x => x.NothingInside()), ("StartCoroutine(Nothing())", x => x.StartCoroutine(x.Nothing())),
                ("StartCoroutine(NothingInside())", x => x.StartCoroutine(x.NothingInside())), ("OneFrame()", x => x.OneFrame()),
                ("a coroutine that ended", x => x.ended), ("null", x => null), ("Middle(Nothing)", x => x.Middle(x.Nothing)),
            })
            {
                var w = Made();
                w.ended = w.StartCoroutine(w.Nothing());
                w.StartCoroutine(w.Once(() => wait(w)));
                yield return Frames(5);
                Measured("one `yield return " + what + "`", string.Join(", ", w.said));
                Assert.AreEqual(what == "Middle(Nothing)" ? "begun@0, middle goes on@1, middle ends@2, on@2" : "begun@0, on@1", string.Join(", ", w.said), what);
            }
        }

        // ---- Stopping itself ----

        // A coroutine that stops itself goes on to its next yield and ends there: what it would wait for next never begins.
        // One run in another's frame that stops that one goes on to its own end; and so does one of its own
        IEnumerator Stop(string what, Func<Waiting, IEnumerator> outer, string expected)
        {
            var w = Made();
            w.outer = w.StartCoroutine(outer(w));
            yield return Frames(8);
            Measured(what, string.Join(", ", w.said));
            Assert.AreEqual(expected, string.Join(", ", w.said), what);
        }

        const string Inner = "outer@0, inner after@1, inner on@2, inner ends@3";

        [UnityTest] public IEnumerator ACoroutineThatStopsItself() { yield return Stop("a coroutine that stops itself", w => w.StopsItself(), "before@1, after@1"); }
        [UnityTest] public IEnumerator ACoroutineThatStopsItselfThenRunsAnother() { yield return Stop("...then waits for another", w => w.StopsItselfThenRuns(), "after@1"); }
        [UnityTest] public IEnumerator AnInnerThatStopsItsOuter() { yield return Stop("an inner that stops its outer", w => w.Outer(() => w.Stops(() => w.StopCoroutine(w.outer))), Inner); }
        [UnityTest] public IEnumerator AnInnerOfAnInnerThatStopsTheOuter() { yield return Stop("an inner of an inner that stops the outer", w => w.Outer(() => w.Middle(() => w.Stops(() => w.StopCoroutine(w.outer)))), Inner + ", middle goes on@3, middle ends@4"); }
        [UnityTest] public IEnumerator AnInnerThatStopsAll() { yield return Stop("an inner that stops all", w => w.Outer(() => w.Stops(() => w.StopAllCoroutines())), "outer@0, inner after@1"); }
        [UnityTest] public IEnumerator AStartedInnerThatStopsItsOuter() { yield return Stop("a started inner that stops its outer", w => w.OuterStarted(() => w.Stops(() => w.StopCoroutine(w.outer))), Inner); }
        [UnityTest] public IEnumerator AHeldInnerThatStopsItself() { yield return Stop("a held inner that stops itself", w => w.Holder(() => w.Stops(() => w.StopCoroutine(w.held))), "inner after@1"); }

        [UnityTest]
        public IEnumerator AnInnerThatStopsItsOuterByItsName()
        {
            var w = Made();
            w.StartCoroutine(nameof(Waiting.Named));
            yield return Frames(8);
            Measured("an inner that stops its outer by its name", string.Join(", ", w.said));
            Assert.AreEqual(Inner, string.Join(", ", w.said));
        }

        // Turned off by itself: Unity stops them all
        [UnityTest]
        public IEnumerator ACoroutineThatTurnsItsObjectOff()
        {
            yield return Stop("a coroutine that turns its object off", w => w.Outer(() => w.Stops(() => w.gameObject.SetActive(false))), "outer@0, inner after@1");
        }
    }
}
