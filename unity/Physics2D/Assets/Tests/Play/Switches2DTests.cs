// The Switches2D scene, played in Unity (Assets/Editor/SwitchesSetup2D.cs makes it): the 2D
// colliders of objects with no simulated class, changed by another's code through its Inspector's fields, go as Unity's
// own beside them do, and so does a joint. A crate rests on each at the 59th step, the tilemap's off until the 5th, and so
// is the rope that then holds a ball; at the 99th the one in the
// wall's polygon, several pieces, is on the floor and the others are not; at the 170th the wall's first is a trigger, its
// child's collider a meter lower with its crate, and both crates of the platform turned over are through it.
// The scene is not in Build Settings, so it is opened by its path: an editor's test.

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

namespace Yard2D.Tests
{
    public class Switches2DTests
    {
        const string Scene = "Assets/Scenes/Switches2D.unity";

        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            Assert.IsNotNull(GameObject.Find("SwitchWall"), "the Switches2D scene has the wall (Assets/Editor/SwitchesSetup2D.cs)");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            Runners.Make();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            runner.physicsMirror = PhysicsMirror.WhenAsked;
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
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
        public IEnumerator AnotherObjectsCollidersGoAsUnitysOwnDo()
        {
            var mine = GameObject.Find("Shutter").GetComponent<Shutter2D>();
            var theirs = GameObject.Find("UnityShutter").GetComponent<UnityShutter2D>();
            var at = new[] { 59, 99, 170 };
            const int crates = 6;
            var (my, their) = (new float[at.Length, crates], new float[at.Length, crates]);
            var (rope, unitysRope) = (GameObject.Find("SwitchRope"), GameObject.Find("UnitySwitchRope"));
            // How high each side's crates are at each of those steps of its own
            bool Seen()
            {
                for (var i = 0; i < at.Length; i++)
                    for (var c = 0; c < crates; c++)
                    {
                        if (mine.ticks <= at[i]) my[i, c] = GameObject.Find("SwitchCrate" + c).transform.position.y;
                        if (theirs.ticks <= at[i]) their[i, c] = GameObject.Find("UnitySwitchCrate" + c).transform.position.y;
                    }
                return mine.ticks > at[at.Length - 1] && theirs.ticks > at[at.Length - 1];
            }
            Time.captureDeltaTime = Time.fixedDeltaTime; // One step a frame, so each count is seen
            try
            {
                yield return Until(Seen, 60, "170 steps of each side");
            }
            finally
            {
                Time.captureDeltaTime = 0;
            }
            for (var i = 0; i < at.Length; i++)
                for (var c = 0; c < crates; c++)
                {
                    Debug.Log($"[measured] step {at[i]}, crate {c}: the simulation's at {my[i, c]:0.000}, Unity's at {their[i, c]:0.000}");
                    Assert.AreEqual(their[i, c], my[i, c], 0.05f, $"crate {c} is where Unity's own is at step {at[i]}");
                }
            var (hangs, unitysHangs) = (rope.transform.position.y, unitysRope.transform.position.y);
            var (catcher, unitysCatcher) = (rope.GetComponent<Catcher2D>(), unitysRope.GetComponent<UnityCatcher2D>());
            Assert.IsTrue(catcher.wasOff && unitysCatcher.wasOff, "each side's code reads its rope as off at first");
            Assert.IsTrue(catcher.caught && unitysCatcher.caught, "...and as on once it turned it on");
            Debug.Log($"[measured] the ball on the rope turned on by code: the simulation's at {hangs:0.000}, Unity's at {unitysHangs:0.000}");
            Assert.AreEqual(4.5f, unitysHangs, 0.05f, "Unity's rope turned on holds its ball");
            Assert.AreEqual(unitysHangs, hangs, 0.05f, "a joint that's off in the Inspector and turned on by code holds as Unity's own does");
            for (var c = 0; c < crates; c++) Assert.Greater(my[0, c], 2, $"crate {c} rests at step 59");
            Assert.AreEqual(2.75f, my[1, 0], 0.05f, "the wall's first collider holds its crate as its second goes");
            Assert.AreEqual(0.25f, my[1, 1], 0.05f, "...whose crate falls");
            Assert.AreEqual(0.25f, my[2, 0], 0.05f, "the first made a trigger lets its crate fall");
            Assert.AreEqual(1.75f, my[2, 2], 0.05f, "the child's moved a meter down, its crate with it");
            Assert.AreEqual(3.25f, my[2, 3], 0.05f, "the tilemap's turned on holds its crate");
            Assert.AreEqual(0.25f, my[2, 4], 0.05f, "the platform turned over lets its first box's crate through");
            Assert.AreEqual(0.25f, my[2, 5], 0.05f, "...and its second's");
            Assert.AreEqual(theirs.found, mine.found, "as many of the wall's colliders are on as of Unity's");
            Assert.AreEqual(2, mine.found, "the wall's first and its child's");
            Assert.IsFalse(mine.shut || theirs.shut, "the second is off, as each side's code reads");
            // A collider of several pieces is one to whoever asks, as Unity's is
            Debug.Log($"[measured] the cup and its crate: a ray meets {mine.rays} (Unity's {theirs.rays}), a line {mine.lines} ({theirs.lines}), " +
                $"a circle {mine.circles} ({theirs.circles}), a box {mine.boxes} ({theirs.boxes}); about it {mine.around} ({theirs.around}), in a box " +
                $"{mine.inBox} ({theirs.inBox}); cast itself it meets the crate {mine.swept} time ({theirs.swept}); its " +
                $"closest point {mine.closest:F4} ({theirs.closest:F4}), {mine.apart} from the child's ({theirs.apart}); a ray along the tiles meets " +
                $"{mine.tileRays} ({theirs.tileRays}), a box over them {mine.tilesAround} ({theirs.tilesAround})");
            Assert.AreEqual((2, 2, 2, 2), (mine.rays, mine.lines, mine.circles, mine.boxes), "each cast meets the cup once, and the crate in it");
            Assert.AreEqual((1, 2, 2), (mine.ofSecond, mine.around, mine.inBox), "...by its own collider, and so does each overlap");
            Assert.AreEqual((1, 1), (mine.tileRays, mine.tilesAround), "the tilemap's three tiles are one collider");
            Assert.AreEqual((theirs.rays, theirs.lines, theirs.circles, theirs.boxes), (mine.rays, mine.lines, mine.circles, mine.boxes), "as many as Unity's");
            Assert.AreEqual((theirs.ofSecond, theirs.around, theirs.inBox), (mine.ofSecond, mine.around, mine.inBox), "...as Unity's");
            Assert.AreEqual((theirs.tileRays, theirs.tilesAround), (mine.tileRays, mine.tilesAround), "...as Unity's");
            Assert.IsTrue(mine.touching && theirs.touching, "the cup touches its crate, by the piece that's under it");
            Assert.IsTrue(mine.holds && theirs.holds, "a point in its other wall is in it");
            Assert.AreEqual((1, 1), (theirs.swept, mine.swept), "the cup cast over its crate meets it once, whichever pieces do");
            Assert.AreEqual(0, Vector2.Distance(theirs.closest, mine.closest), 0.01f, "its closest point is on its nearest piece");
            Assert.AreEqual(theirs.apart, mine.apart, 0.02f, "...as far from the child's collider");
            // The mirror has each of Unity's colliders as the match's: the wall's first a trigger, its second off, the
            // child's a meter down, the tilemap's on
            var wall = GameObject.Find("SwitchWall");
            Assert.IsTrue(wall.GetComponent<BoxCollider2D>().isTrigger && wall.GetComponent<BoxCollider2D>().enabled, "the mirror has the wall's first a trigger");
            Assert.IsFalse(wall.GetComponent<PolygonCollider2D>().enabled, "...its second, a polygon of several pieces, off");
            Assert.IsFalse(wall.GetComponent<PolygonCollider2D>().isTrigger, "...and no trigger");
            var knob = GameObject.Find("SwitchKnob").GetComponent<Collider2D>().offset;
            Assert.AreEqual(0, Vector2.Distance(new Vector2(0, -1), knob), 1e-3f, $"...the child's a meter down, at {knob:F6}");
            Assert.IsTrue(GameObject.Find("SwitchTiles").GetComponent<Collider2D>().enabled, "...the tilemap's on");
        }
    }
}
#endif
