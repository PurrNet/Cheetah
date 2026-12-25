// The Tilemap2D scene, played in Unity (Assets/Editor/TilemapSetup2D.cs makes it):
// five levels of tiles, a Tilemap with a TilemapCollider2D alone, one merged by a CompositeCollider2D into polygons on
// the Static Rigidbody2D the composite requires, one merged into outlines, one set to merge into a composite that's
// turned off, and one set to merge with no composite. purr bakes each from the shapes the
// editor exported of it, and a crate a meter wide drops onto each beside its twin that UnityOnlyPhysics keeps Unity's,
// 15 meters on, onto a level Unity's own 2D physics has. The scene is not in Build Settings (the match starts in the
// Physics2D scene), so it is opened by its path, which an editor does and a player doesn't: these are an editor's tests.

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
    public class Tilemap2DTests
    {
        const string Scene = "Assets/Scenes/Tilemap2D.unity";
        static readonly string[] Levels = { "Tiles", "Merged", "Outlined", "Unmerged", "Lone" };

        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            foreach (var level in Levels)
            {
                Assert.IsNotNull(GameObject.Find(level + "Crate"), $"the Tilemap2D scene has {level}Crate (Assets/Editor/TilemapSetup2D.cs)");
                Assert.IsNotNull(GameObject.Find("Unity" + level + "Crate"), $"...and its twin, Unity{level}Crate");
            }
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            // As Play does for a scene with simulated classes (PurrIdentities.RunnerForOpenScenes)
            Runners.Make();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Array.TrueForAll(Levels, level => Shown(GameObject.Find(level + "Crate"))), 30,
                               "the match to show the five crates");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static bool Shown(GameObject item) => item != null && item.TryGetComponent<PurrEntity>(out var view) && view.showing;

        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        // Waits until `item` stays within a millimeter of where it is for half a second, by the clock
        static IEnumerator Resting(GameObject item, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            var at = item.transform.position;
            var still = Time.realtimeSinceStartup;
            while (Time.realtimeSinceStartup - still < 0.5f)
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what} to come to rest; it's at {item.transform.position}");
                yield return null;
                if (Vector3.Distance(at, item.transform.position) > 1e-3f)
                {
                    at = item.transform.position;
                    still = Time.realtimeSinceStartup;
                }
            }
        }

        // Waits until `item` rests (Resting) or has fallen through its level, below y = -5
        static IEnumerator RestingOrThrough(GameObject item, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            var at = item.transform.position;
            var still = Time.realtimeSinceStartup;
            while (Time.realtimeSinceStartup - still < 0.5f && item.transform.position.y > -5)
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what} to come to rest or fall through; it's at {item.transform.position}");
                yield return null;
                if (Vector3.Distance(at, item.transform.position) > 1e-3f)
                {
                    at = item.transform.position;
                    still = Time.realtimeSinceStartup;
                }
            }
        }

        // Each crate falls 4 meters onto its level of tiles and does what its twin does on Unity's own. Where the twin
        // rests (every level whose tiles collide in Unity: a tilemap alone, merged into polygons or outlines, set to
        // merge into a composite that's off, or set to merge with no composite), the crate rests with its center half
        // a meter above the tiles' top: within 5 millimeters of 0.5 and 2.5 centimeters of its twin (Unity's rests 1.4 to
        // 2 centimeters higher, on its Default Contact Offset), level, and within 2 centimeters of where it fell along x.
        // Not of its twin's x: Unity's own crate on separate tiles catches on their seams, and was seen to slide 9 cm
        // in one run and none in another of the same scene. Where the twin falls through, so does the crate. What each
        // rests at, against its twin, is logged as `[measured]` lines
        [UnityTest]
        public IEnumerator ACrateDroppedOnATilemapLandsAsUnitysOwnDoes()
        {
            var failed = new System.Collections.Generic.List<string>();
            void Check(bool holds, string what)
            {
                if (!holds) failed.Add(what);
            }
            foreach (var level in Levels)
            {
                var crate = GameObject.Find(level + "Crate");
                var twin = GameObject.Find("Unity" + level + "Crate");
                Assert.IsNull(crate.GetComponent<Rigidbody2D>(), $"{level}Crate's body is the simulation's");
                yield return Until(() => crate.transform.position.y < 2 && twin.transform.position.y < 2, 20, $"{level}Crate and its twin to fall 2.5 meters");
                yield return RestingOrThrough(twin, 20, "Unity" + level + "Crate");
                yield return RestingOrThrough(crate, 20, level + "Crate");
                var at = crate.transform.position;
                var unitys = twin.transform.position;
                var through = unitys.y < -5;
                Debug.Log($"[measured] Tilemap2D {level}: Unity's twin {(through ? "fell through" : "rests")} at y {unitys.y:F4}; the simulation's crate at y {at.y:F4}, "
                          + $"{at.y - unitys.y:+0.0000;-0.0000} m from the twin's height, x drift {at.x - (unitys.x - 15):+0.0000;-0.0000} m from the twin's, "
                          + $"{at.x - LandedX(level):+0.0000;-0.0000} m from where it was dropped, turned {Mathf.DeltaAngle(0, crate.transform.eulerAngles.z):F3} degrees");
                if (through)
                {
                    Check(at.y < -5f, $"{level}Crate falls through its level as its twin does through Unity's; it's at y {at.y}");
                    continue;
                }
                Check(Mathf.Abs(at.y - 0.5f) <= 0.005f, $"{level}Crate rests half a meter above the tiles' top, on the {level} level; it's at y {at.y}");
                Check(Mathf.Abs(at.y - unitys.y) <= 0.025f, $"{level}Crate rests where its twin does on Unity's own: y {at.y} against {unitys.y}");
                Check(Mathf.Abs(at.x - LandedX(level)) <= 0.02f, $"{level}Crate lands where it fell along x: x {at.x} against {LandedX(level)}");
                Check(Mathf.Abs(Mathf.DeltaAngle(0, crate.transform.eulerAngles.z)) <= 0.5f, $"{level}Crate lands level");
            }
            Assert.IsEmpty(failed, string.Join("\n", failed));
        }

        // Where a level's crate was dropped along x (TilemapSetup2D: three quarters of a meter right of the level's Grid)
        static float LandedX(string level) => GameObject.Find(level).transform.position.x + 0.75f;
    }
}
#endif
