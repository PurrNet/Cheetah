// Unity's own objects turned off and on under others, with no match in the test: plain MonoBehaviours that write down
// each message Unity sends them, in order, as "<name> <message>". Each sequence is one the lowering of a simulated
// game's turns takes as its measure
// (compiler/tests/e2e/identity_active_children_test.c, whose ticks these are), and each test logs what it heard as a
// [measured] line, which run.mjs prints. A test logs every sequence before it holds any to what it expects, so one run
// measures them all. An object made off has its script added while it is off, as an object saved off has: Unity has
// sent it nothing.

using System.Collections;
using System.Collections.Generic;
using NUnit.Framework;
using UnityEngine;
using UnityEngine.TestTools;

namespace Identities.Tests
{
    public class TurnHeard : MonoBehaviour
    {
        public static readonly List<string> said = new List<string>();

        // (a copy's Awake comes before its name can be set: "(Clone)" is left out)
        string Named => name.Replace("(Clone)", "");

        void Awake() => said.Add(Named + " Awake");
        void OnEnable() => said.Add(Named + " OnEnable");
        void OnDisable() => said.Add(Named + " OnDisable");
        void Start() => said.Add(Named + " Start");
        void OnDestroy() => said.Add(Named + " OnDestroy");
    }

    public class UnityActiveTests
    {
        readonly List<GameObject> made = new List<GameObject>();
        // What differed from what a test expects, held until its end (Unheard)
        readonly List<string> differed = new List<string>();

        [TearDown]
        public void Gone()
        {
            foreach (var o in made)
                if (o != null) Object.Destroy(o);
            made.Clear();
            differed.Clear();
        }

        GameObject Make(string name, GameObject parent = null, bool on = true)
        {
            var o = new GameObject(name);
            made.Add(o);
            if (parent != null) o.transform.SetParent(parent.transform, false);
            if (!on) o.SetActive(false);
            o.AddComponent<TurnHeard>();
            return o;
        }

        // A frame for what was made to start (and what an earlier test left to go), and nothing heard from then
        static IEnumerator Settled()
        {
            yield return null;
            TurnHeard.said.Clear();
        }

        void Heard(string what, params string[] expected)
        {
            var got = string.Join(", ", TurnHeard.said);
            Debug.Log("[measured] " + what + ", Unity " + Application.unityVersion + ": " + (got.Length > 0 ? got : "nothing"));
            var want = string.Join(", ", expected);
            if (got != want) differed.Add(what + ": expected \"" + want + "\", heard \"" + got + "\"");
            TurnHeard.said.Clear();
        }

        // Unity 6000.6 turns an object's children on before it, and starts them in that order (measured on 6000.6.12f1);
        // 6000.0 to 6000.3 turn the parent on first. A turn off, and a copy's Awake and OnEnable, are children last on
        // both. The simulation keeps 6000.0's order on every editor
        static readonly bool childrenOnFirst = OnFirstFrom(Application.unityVersion);

        static bool OnFirstFrom(string version)
        {
            var parts = version.Split('.');
            return parts.Length >= 2 && int.TryParse(parts[0], out var major) && int.TryParse(parts[1], out var minor)
                && (major > 6000 || (major == 6000 && minor >= 6));
        }

        // A sequence turned on: the parent's first, or its children's first where this editor does that
        static string[] On(params string[] parentFirst)
        {
            if (!childrenOnFirst) return parentFirst;
            var reversed = (string[])parentFirst.Clone();
            System.Array.Reverse(reversed);
            return reversed;
        }

        // ...and at a test's end, whether every sequence was as expected
        void Unheard() => Assert.IsEmpty(differed, string.Join("\n", differed));

        // Ticks 2, 3, 14 and 15: a turn goes down depth first and passes over an object off by its own flag and what is
        // under it, OnDisable children first and OnEnable parent first; one on by itself under an object that is off
        // hears nothing, and wakes with the rest as that object comes on, each object's Awake and OnEnable in turn,
        // their Starts after
        [UnityTest]
        public IEnumerator ATurnGoesDown()
        {
            var p = Make("P");
            var a = Make("A", p);
            Make("A1", a);
            Make("B", p);
            var s = Make("S", p, on: false);
            Make("S1", s);
            var s2 = Make("S2", s, on: false);
            yield return Settled();
            p.SetActive(false);
            Heard("a parent turned off", "A1 OnDisable", "A OnDisable", "B OnDisable", "P OnDisable");
            p.SetActive(true);
            Heard("a parent turned on", childrenOnFirst ? new[] { "A1 OnEnable", "A OnEnable", "B OnEnable", "P OnEnable" } : new[] { "P OnEnable", "A OnEnable", "A1 OnEnable", "B OnEnable" });
            s2.SetActive(true);
            Heard("an object on by itself under one that is off");
            s.SetActive(true);
            Heard("objects never on, turned on", childrenOnFirst ? new[] { "S1 Awake", "S1 OnEnable", "S2 Awake", "S2 OnEnable", "S Awake", "S OnEnable" } : new[] { "S Awake", "S OnEnable", "S1 Awake", "S1 OnEnable", "S2 Awake", "S2 OnEnable" });
            yield return null;
            Heard("their Starts", childrenOnFirst ? new[] { "S1 Start", "S2 Start", "S Start" } : new[] { "S Start", "S1 Start", "S2 Start" });
            Unheard();
        }

        // Tick 7: a parent off, then its child moved to the root, in one frame
        [UnityTest]
        public IEnumerator AParentOffThenItsChildMovedOut()
        {
            var p = Make("P");
            var c = Make("C", p);
            yield return Settled();
            p.SetActive(false);
            c.transform.SetParent(null);
            Heard("a parent off, then its child moved out", "C OnDisable", "P OnDisable", "C OnEnable");
            Unheard();
        }

        // Tick 8: the child moved to the root, then its parent off
        [UnityTest]
        public IEnumerator AChildMovedOutThenItsParentOff()
        {
            var p = Make("P");
            var c = Make("C", p);
            yield return Settled();
            c.transform.SetParent(null);
            p.SetActive(false);
            Heard("a child moved out, then its parent off", "P OnDisable");
            Unheard();
        }

        // Tick 9: a parent off, then its child destroyed. The simulation's differs: the child hears its OnDestroy as the
        // code destroys it, before the parent's OnDisable (unity/dev.purrnet.cheetah/Documentation~/active.md, "Where it behaves differently from Unity")
        [UnityTest]
        public IEnumerator AParentOffThenItsChildDestroyed()
        {
            var p = Make("P");
            var c = Make("C", p);
            yield return Settled();
            p.SetActive(false);
            Object.Destroy(c);
            yield return null;
            Heard("a parent off, then its child destroyed", "C OnDisable", "P OnDisable", "C OnDestroy");
            Unheard();
        }

        // Tick 10: the child destroyed, then its parent off. The simulation's differs as tick 9's does
        [UnityTest]
        public IEnumerator AChildDestroyedThenItsParentOff()
        {
            var p = Make("P");
            var c = Make("C", p);
            yield return Settled();
            Object.Destroy(c);
            p.SetActive(false);
            yield return null;
            Heard("a child destroyed, then its parent off", "C OnDisable", "P OnDisable", "C OnDestroy");
            Unheard();
        }

        // Ticks 5 and 6: an object moved under one that is off, and back out
        [UnityTest]
        public IEnumerator AnObjectMovedUnderOneThatIsOff()
        {
            var q = Make("Q");
            var c = Make("C");
            yield return Settled();
            q.SetActive(false);
            TurnHeard.said.Clear();
            c.transform.SetParent(q.transform);
            Heard("an object moved under one that is off", "C OnDisable");
            c.transform.SetParent(null);
            Heard("and back out", "C OnEnable");
            Unheard();
        }

        // Tick 11: a parent off and on again in one frame
        [UnityTest]
        public IEnumerator AParentOffAndOnInOneFrame()
        {
            var p = Make("P");
            Make("C", p);
            yield return Settled();
            p.SetActive(false);
            p.SetActive(true);
            Heard("a parent off and on in one frame", childrenOnFirst ? new[] { "C OnDisable", "P OnDisable", "C OnEnable", "P OnEnable" } : new[] { "C OnDisable", "P OnDisable", "P OnEnable", "C OnEnable" });
            Unheard();
        }

        // Ticks 12 and 13: a copy of an object with a child, made and turned off at once, and on the next frame. The one
        // copied is under an object that is off, so that it hears nothing itself, and the copy, at the root, is on
        [UnityTest]
        public IEnumerator ACopyMadeAndTurnedOffAtOnce()
        {
            var shelf = Make("Shelf", on: false);
            var crate = Make("Crate", shelf);
            Make("Lid", crate);
            yield return Settled();
            var copy = Object.Instantiate(crate);
            made.Add(copy);
            copy.SetActive(false);
            Heard("a copy made and turned off at once", "Crate Awake", "Crate OnEnable", "Lid Awake", "Lid OnEnable", "Lid OnDisable", "Crate OnDisable");
            yield return null;
            Heard("a frame after", new string[0]);
            copy.SetActive(true);
            Heard("the copy turned on", On("Crate OnEnable", "Lid OnEnable"));
            yield return null;
            Heard("their Starts after", On("Crate Start", "Lid Start"));
            Unheard();
        }
    }
}
