// The Follows scene, played in Unity (Assets/Editor/FollowsSetup.cs makes it): colliders whose objects the simulated code
// moves are where their objects are, to the simulation's rays as to Unity's own beside them, and are shown there; and
// a body under a moving one is shown where its body is. And each is as large as Unity's own once its object is sized.
// The scene is not in Build Settings (the match starts in the Physics scene), so it is opened by its path, which an
// editor does and a player doesn't: an editor's test.

#if UNITY_EDITOR
using System;
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Yard.Tests
{
    public class FollowsTests
    {
        const string Scene = "Assets/Scenes/Follows.unity";

        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            Assert.IsNotNull(GameObject.Find("Skater"), "the Follows scene has the Skater (Assets/Editor/FollowsSetup.cs)");
            Runners.Make();
            runner = Object.FindAnyObjectByType<PurrRunner>();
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

        static Vector3 At(string name) => GameObject.Find(name).transform.position;

        [UnityTest]
        public IEnumerator CollidersGoWithTheirObjects()
        {
            var skater = GameObject.Find("Skater").GetComponent<Skater>();
            var unitys = GameObject.Find("UnitySkater").GetComponent<UnitySkater>();
            yield return Until(() => skater.ticks > Skater.Asks + 2 && unitys.ticks > Skater.Asks, 20, "both skaters to ask what is where");
            Debug.Log($"[measured] the simulation's rays met {skater.met}, Unity's {unitys.met}");
            Assert.AreEqual(1 + 2 + 16, unitys.met, "Unity's colliders are where its Transforms are, and not where they were (Skater.Met)");
            Assert.AreEqual(unitys.met, skater.met, "the simulation's colliders are where Unity's are");
            Assert.Less(Vector3.Distance(At("Wall"), new Vector3(5, 0, 5)), 0.001f, $"the wall is shown where it was moved, not at {At("Wall")}");
            var blade = skater.blade;
            Assert.Less(Vector3.Distance(blade.localPosition, new Vector3(0, 0, 3)), 0.001f, $"the blade is shown where it was moved, not at {blade.localPosition}");
            Assert.Less(Quaternion.Angle(blade.localRotation, Quaternion.Euler(0, 90, 0)), 0.1f, "...and turned");
        }

        // Of a hull, how high Unity's own rays say it is depends on how PhysX cooks it: a hundredth is let by
        [UnityTest]
        public IEnumerator CollidersAreAsLargeAsTheirObjects()
        {
            var mine = GameObject.Find("Sizer").GetComponent<Sizer>();
            var theirs = GameObject.Find("UnitySizer").GetComponent<UnitySizer>();
            yield return Until(() => mine.ticks > Sizer.Stages * Sizer.Every + 2 && theirs.ticks > Sizer.Stages * Sizer.Every, 20, "both to size what they do");
            var asked = Sizer.Stages * Sizer.Rays * mine.sized.Length;
            Assert.AreEqual(asked, theirs.tops.Count, "Unity's rays, all of them");
            Assert.AreEqual(asked, mine.tops.Count, "the simulation's rays, all of them");
            var wrong = 0;
            for (var stage = 0; stage < Sizer.Stages; stage++)
            {
                var said = $"[measured] at {Sizer.Scale(stage)}:";
                for (var i = 0; i < mine.sized.Length; i++)
                {
                    said += $"\n  {mine.sized[i].name}";
                    for (var ray = 0; ray < Sizer.Rays; ray++)
                    {
                        var at = (stage * mine.sized.Length + i) * Sizer.Rays + ray;
                        said += $" {mine.tops[at]:0.000}";
                        if (Mathf.Abs(mine.tops[at] - theirs.tops[at]) < 0.01f) continue;
                        said += $" (Unity's {theirs.tops[at]:0.000})";
                        wrong++;
                    }
                }
                Debug.Log(said);
            }
            Assert.AreEqual(0, wrong, "places where the simulation's colliders and Unity's own aren't as high (logged)");
            foreach (var each in mine.sized)
                Assert.Less(Vector3.Distance(each.localScale, Vector3.one), 0.001f, $"{each.name} is shown its own size again");
        }

        [UnityTest]
        public IEnumerator ABodyUnderAMovingOneIsShownWhereItIs()
        {
            var skater = GameObject.Find("Skater").GetComponent<Skater>();
            yield return Until(() => skater.ticks > Skater.Asks + 4, 20, "the skater to skate");
            var from = At("Skater");
            float farthest = 0;
            for (var until = skater.ticks + 40; skater.ticks < until;)
            {
                farthest = Mathf.Max(farthest, Vector3.Distance(At("Load"), At("Skater") + new Vector3(0, 2, 0)));
                yield return null;
            }
            Debug.Log($"[measured] the load was shown at most {farthest:F4} from its place on the skater");
            Assert.Greater(Vector3.Distance(At("Skater"), from), 1, "the skater went on");
            Assert.Less(farthest, 0.005f, "the load, sent as far as the skater each tick, is shown on it all the way");
        }
    }
}
#endif
