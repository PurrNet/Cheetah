// Unity's own coroutines, stopped, with no match in the test: plain MonoBehaviours that Unity runs, each fact one
// the lowering of a simulated class's stops takes as its measure.
// A coroutine here counts once inside the StartCoroutine call (it runs to its first wait there) and once a
// frame after; what a stop did is read from how far its count went on in the frames after it.

using System.Collections;
using NUnit.Framework;
using UnityEngine;
using UnityEngine.TestTools;

namespace Identities.Tests
{
    public class Coroutined : MonoBehaviour
    {
        public int counted, by, byStep, innerRuns, innerDone, outerDone, heldDone;
        public float slowed, slowedBy;
        [System.NonSerialized] public Coroutine inner; // Nothing Unity saves: a coroutine as it runs

        public IEnumerator Count()
        {
            while (true)
            {
                counted += 1;
                yield return null;
            }
        }

        public IEnumerator CountBy(int step)
        {
            while (true)
            {
                by += step;
                byStep = step;
                yield return null;
            }
        }

        public IEnumerator Slow(float step)
        {
            while (true)
            {
                slowed += step;
                slowedBy = step;
                yield return null;
            }
        }

        // Waits for an Inner in its own frame
        public IEnumerator Outer()
        {
            yield return Inner();
            outerDone += 1;
        }

        // Starts an Inner, a coroutine of its own, and waits for it
        public IEnumerator Holder()
        {
            yield return StartCoroutine(Inner());
            heldDone += 1;
        }

        // ...started by its name
        public IEnumerator HolderByName()
        {
            yield return StartCoroutine(nameof(Inner));
            heldDone += 1;
        }

        // ...and kept
        public IEnumerator Keeper()
        {
            inner = StartCoroutine(Inner());
            yield return inner;
            heldDone += 1;
        }

        // Three frames
        public IEnumerator Inner()
        {
            innerRuns += 1;
            for (int i = 0; i < 3; i++) yield return null;
            innerDone += 1;
        }
    }

    // An `IEnumerator Start()`, which Unity starts itself
    public class Begun : MonoBehaviour
    {
        public int counted;

        IEnumerator Start()
        {
            while (true)
            {
                counted += 1;
                yield return null;
            }
        }
    }

    public class UnityStopsTests
    {
        GameObject made;

        [TearDown]
        public void Clean()
        {
            if (made != null) Object.Destroy(made);
            made = null;
            LogAssert.ignoreFailingMessages = false;
        }

        Coroutined Made()
        {
            made = new GameObject("Coroutined");
            return made.AddComponent<Coroutined>();
        }

        static IEnumerator Frames(int n)
        {
            for (int i = 0; i < n; i++) yield return null;
        }

        // 1. `StopCoroutine("Count")` of one started by `StartCoroutine(Count())`
        [UnityTest]
        public IEnumerator AStopByNameOfOneStartedByItsEnumerator()
        {
            var c = Made();
            c.StartCoroutine(c.Count());
            yield return Frames(2);
            c.StopCoroutine(nameof(Coroutined.Count));
            int at = c.counted;
            yield return Frames(5);
            Assert.GreaterOrEqual(c.counted - at, 4, "it goes on");
        }

        // 2. Two started by the name, one stop by the name
        [UnityTest]
        public IEnumerator AStopByNameOfTwoStartedByIt()
        {
            var c = Made();
            c.StartCoroutine(nameof(Coroutined.Count));
            c.StartCoroutine(nameof(Coroutined.Count));
            yield return Frames(2);
            c.StopCoroutine(nameof(Coroutined.Count));
            int at = c.counted;
            yield return Frames(5);
            Assert.AreEqual(0, c.counted - at, "both end");
        }

        // 3. Started by the name with an argument
        [UnityTest]
        public IEnumerator AStopByNameOfOneStartedByItWithAnArgument()
        {
            var c = Made();
            c.StartCoroutine(nameof(Coroutined.CountBy), 3);
            yield return Frames(2);
            int before = c.by;
            c.StopCoroutine(nameof(Coroutined.CountBy));
            int at = c.by;
            yield return Frames(5);
            Assert.AreEqual(9, before, "the argument was given");
            Assert.AreEqual(0, c.by - at, "it ends");
        }

        // ...one of each
        [UnityTest]
        public IEnumerator AStopByNameOfOneOfEach()
        {
            var c = Made();
            c.StartCoroutine(c.Count());
            c.StartCoroutine(nameof(Coroutined.Count));
            yield return Frames(2);
            c.StopCoroutine(nameof(Coroutined.Count));
            int at = c.counted;
            yield return Frames(5);
            Assert.That(c.counted - at, Is.InRange(4, 6), "the one started by its enumerator goes on");
        }

        // 4. Coroutines that wait for another, stopped. Each Inner waits three frames; the test waits eight.
        IEnumerator Nest(string what, System.Action<Coroutined> start, System.Action<Coroutined> stop, int innerDone, int outerDone, int heldDone)
        {
            var c = Made();
            start(c);
            stop(c);
            yield return Frames(8);
            Assert.AreEqual(innerDone, c.innerDone, $"{what}: Inners that ended");
            Assert.AreEqual(outerDone, c.outerDone, $"{what}: Outers that ended");
            Assert.AreEqual(heldDone, c.heldDone, $"{what}: holders that went on");
            c.StopAllCoroutines();
        }

        [UnityTest]
        public IEnumerator AnInnerInItsOutersFrameStoppedByItsName()
        {
            yield return Nest("StartCoroutine(Outer()) whose Inner is `yield return Inner();`, then StopCoroutine(\"Inner\")",
                c => c.StartCoroutine(c.Outer()), c => c.StopCoroutine(nameof(Coroutined.Inner)), 1, 1, 0);
        }

        [UnityTest]
        public IEnumerator AnInnerInItsOutersFrameStoppedByItsNameWhereTheOuterWasStartedByName()
        {
            yield return Nest("StartCoroutine(\"Outer\") whose Inner is `yield return Inner();`, then StopCoroutine(\"Inner\")",
                c => c.StartCoroutine(nameof(Coroutined.Outer)), c => c.StopCoroutine(nameof(Coroutined.Inner)), 1, 1, 0);
        }

        [UnityTest]
        public IEnumerator AnOuterStoppedByItsName()
        {
            yield return Nest("StartCoroutine(\"Outer\") whose Inner is `yield return Inner();`, then StopCoroutine(\"Outer\")",
                c => c.StartCoroutine(nameof(Coroutined.Outer)), c => c.StopCoroutine(nameof(Coroutined.Outer)), 0, 0, 0);
        }

        [UnityTest]
        public IEnumerator AnOuterStoppedByWhatStartCoroutineReturned()
        {
            Coroutine outer = null;
            yield return Nest("outer = StartCoroutine(Outer()) whose Inner is `yield return Inner();`, then StopCoroutine(outer)",
                c => outer = c.StartCoroutine(c.Outer()), c => c.StopCoroutine(outer), 0, 0, 0);
        }

        [UnityTest]
        public IEnumerator AHolderStoppedByItsName()
        {
            yield return Nest("StartCoroutine(\"Holder\") that is `yield return StartCoroutine(Inner());`, then StopCoroutine(\"Holder\")",
                c => c.StartCoroutine(nameof(Coroutined.Holder)), c => c.StopCoroutine(nameof(Coroutined.Holder)), 1, 0, 0);
        }

        [UnityTest]
        public IEnumerator AHoldersInnerStartedByItsEnumeratorStoppedByItsName()
        {
            yield return Nest("StartCoroutine(Holder()) that is `yield return StartCoroutine(Inner());`, then StopCoroutine(\"Inner\")",
                c => c.StartCoroutine(c.Holder()), c => c.StopCoroutine(nameof(Coroutined.Inner)), 1, 0, 1);
        }

        [UnityTest]
        public IEnumerator AHoldersInnerStartedByItsNameStoppedByItsName()
        {
            yield return Nest("StartCoroutine(HolderByName()) that is `yield return StartCoroutine(\"Inner\");`, then StopCoroutine(\"Inner\")",
                c => c.StartCoroutine(c.HolderByName()), c => c.StopCoroutine(nameof(Coroutined.Inner)), 0, 0, 0);
        }

        [UnityTest]
        public IEnumerator AKeptInnerStoppedByWhatStartCoroutineReturned()
        {
            yield return Nest("StartCoroutine(Keeper()) that is `inner = StartCoroutine(Inner()); yield return inner;`, then StopCoroutine(inner)",
                c => c.StartCoroutine(c.Keeper()), c => c.StopCoroutine(c.inner), 0, 0, 0);
        }

        [UnityTest]
        public IEnumerator EveryNestStoppedAtOnce()
        {
            yield return Nest("StartCoroutine(Outer()) and StartCoroutine(Holder()), then StopAllCoroutines()",
                c => { c.StartCoroutine(c.Outer()); c.StartCoroutine(c.Holder()); }, c => c.StopAllCoroutines(), 0, 0, 0);
        }

        // 5. StopAllCoroutines: everything of that one script however it was started, and nothing of another script
        // on the same GameObject
        [UnityTest]
        public IEnumerator StopAllCoroutinesEndsOneScriptsAlone()
        {
            var c = Made();
            var beside = made.AddComponent<Coroutined>();
            c.StartCoroutine(c.Count());
            c.StartCoroutine(nameof(Coroutined.Count));
            c.StartCoroutine(nameof(Coroutined.CountBy), 2);
            beside.StartCoroutine(beside.Count());
            beside.StartCoroutine(nameof(Coroutined.Count));
            yield return Frames(2);
            c.StopAllCoroutines();
            int counted = c.counted, by = c.by, besides = beside.counted;
            yield return Frames(5);
            Assert.AreEqual(0, c.counted - counted, "its own, by its enumerator and by its name");
            Assert.AreEqual(0, c.by - by, "its own, by its name with an argument");
            Assert.That(beside.counted - besides, Is.InRange(8, 12), "the other script's go on");
        }

        // 6. StopCoroutine(IEnumerator): the one kept, and a new one of the same method
        [UnityTest]
        public IEnumerator AStopByTheEnumeratorItWasStartedWith()
        {
            var c = Made();
            var routine = c.Count();
            c.StartCoroutine(routine);
            yield return Frames(2);
            c.StopCoroutine(routine);
            int at = c.counted;
            yield return Frames(5);
            Assert.AreEqual(0, c.counted - at, "it ends");
        }

        [UnityTest]
        public IEnumerator AStopByAnotherEnumeratorOfTheMethod()
        {
            var c = Made();
            c.StartCoroutine(c.Count());
            yield return Frames(2);
            c.StopCoroutine(c.Count());
            int at = c.counted;
            yield return Frames(5);
            Assert.GreaterOrEqual(c.counted - at, 4, "it goes on: the stop names an enumerator nothing runs");
        }

        // What StartCoroutine returned, of one started by the name
        [UnityTest]
        public IEnumerator AStopByWhatStartCoroutineReturnedOfOneStartedByName()
        {
            var c = Made();
            var counting = c.StartCoroutine(nameof(Coroutined.Count));
            yield return Frames(2);
            c.StopCoroutine(counting);
            int at = c.counted;
            yield return Frames(5);
            Assert.AreEqual(0, c.counted - at, "it ends");
        }

        // Whose a coroutine is: the script's StartCoroutine was called on, whoever's method it runs
        [UnityTest]
        public IEnumerator ACoroutineIsTheScriptsItWasStartedOn()
        {
            var c = Made();
            var other = new GameObject("Other").AddComponent<Coroutined>();
            try
            {
                c.StartCoroutine(other.Count());
                yield return Frames(2);
                other.StopAllCoroutines();
                int at = other.counted;
                yield return Frames(3);
                int afterOthers = other.counted - at;
                c.StopAllCoroutines();
                at = other.counted;
                yield return Frames(3);
                Assert.GreaterOrEqual(afterOthers, 2, "the other's stop leaves it");
                Assert.AreEqual(0, other.counted - at, "the starter's stop ends it");
            }
            finally
            {
                Object.Destroy(other.gameObject);
            }
        }

        // 7. `IEnumerator Start()`: Unity starts it by its name, which StopCoroutine finds; StopAllCoroutines ends it
        Begun MadeBegun()
        {
            made = new GameObject("Begun");
            return made.AddComponent<Begun>();
        }

        [UnityTest]
        public IEnumerator AStartCoroutineStoppedByItsName()
        {
            var b = MadeBegun();
            yield return Frames(2);
            Assert.Greater(b.counted, 0, "it was started");
            b.StopCoroutine("Start");
            int at = b.counted;
            yield return Frames(5);
            Assert.AreEqual(0, b.counted - at, "it ends: Unity started it by its name");
        }

        [UnityTest]
        public IEnumerator AStartCoroutineStoppedWithTheRest()
        {
            var b = MadeBegun();
            yield return Frames(2);
            Assert.Greater(b.counted, 0, "it was started");
            b.StopAllCoroutines();
            int at = b.counted;
            yield return Frames(5);
            Assert.AreEqual(0, b.counted - at, "it ends");
        }

        // 8. A start by a name with a value: Unity turns it into the parameter's type. Where it can't, it says so in its
        // log, which the test lets by, and the coroutine never runs.
        IEnumerator StartedByName(System.Action<Coroutined> start, System.Action<Coroutined> check)
        {
            LogAssert.ignoreFailingMessages = true;
            var c = Made();
            try
            {
                start(c);
            }
            catch (System.Exception)
            {
                // A throw is a start that failed too
            }
            yield return Frames(3);
            check(c);
        }

        [UnityTest]
        public IEnumerator AStartByNameWithAnIntForAFloat()
        {
            yield return StartedByName(c => c.StartCoroutine(nameof(Coroutined.Slow), 2), c =>
            {
                Assert.Greater(c.slowed, 0f, "it runs");
                Assert.AreEqual(2f, c.slowedBy, "with 2 as 2f: the int is widened");
            });
        }

        [UnityTest]
        public IEnumerator AStartByNameWithADoubleForAFloat()
        {
            yield return StartedByName(c => c.StartCoroutine(nameof(Coroutined.Slow), 0.1), c =>
            {
                Assert.Greater(c.slowed, 0f, "it runs");
                Assert.AreEqual((float)0.1, c.slowedBy, "with 0.1 as C#'s cast makes it a float");
            });
        }

        // A `float` or a `double` for an `int`: Unity starts it, the value cut toward zero, and the test says what each
        // value reached it as
        [UnityTest]
        public IEnumerator AStartByNameWithAFloatForAnInt()
        {
            var handed = new object[] { 2.5f, 2.7f, 3.5f, -2.7f, -2.5f, 2.7, 3.5 };
            var reached = new int[handed.Length];
            for (int i = 0; i < handed.Length; i++)
            {
                var c = Made();
                c.StartCoroutine(nameof(Coroutined.CountBy), handed[i]);
                yield return null;
                reached[i] = c.byStep;
                Object.Destroy(made);
                yield return null;
            }
            var said = new System.Collections.Generic.List<string>();
            for (int i = 0; i < handed.Length; i++)
                said.Add($"{handed[i]} ({handed[i].GetType().Name}) as {reached[i]}");
            Debug.Log($"[measured] a start by a name of a coroutine that takes an int, Unity {Application.unityVersion}: " + string.Join(", ", said));
            // Toward zero, as C#'s cast goes (run 4 of 2026-12-06 found it so, where System.Convert's rounding was guessed)
            Assert.AreEqual(new[] { 2, 2, 3, -2, -2, 2, 3 }, reached, string.Join(", ", said));
        }

        [UnityTest]
        public IEnumerator AStartByNameWithNoValueForOneThatTakesOne()
        {
            yield return StartedByName(c => c.StartCoroutine(nameof(Coroutined.CountBy)), c => Assert.AreEqual(0, c.by, "it never runs"));
        }

        [UnityTest]
        public IEnumerator AStartByNameWithAValueForOneThatTakesNone()
        {
            yield return StartedByName(c => c.StartCoroutine(nameof(Coroutined.Count), 1), c => Assert.Greater(c.counted, 0, "it runs, with the value left out"));
        }
    }
}
