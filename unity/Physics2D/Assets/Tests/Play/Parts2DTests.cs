// The Parts2D scene, played in Unity (Assets/Editor/PartsSetup2D.cs makes it): objects under a body, with no simulated
// class of their own, turned off and on by the GameObject fields of the body's script. The body's center of mass, its
// mass, the colliders a ray meets and what a trigger is told of go as Unity's own beside them do, and Unity's objects are
// off and on as the match's are, a UI panel's among them.
// The scene is not in Build Settings, so it is opened by its path: an editor's test.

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

namespace Yard2D.Tests
{
    public class Parts2DTests
    {
        const string Scene = "Assets/Scenes/Parts2D.unity";

        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            Assert.IsNotNull(GameObject.Find("Goalie"), "the Parts2D scene has the goalie (Assets/Editor/PartsSetup2D.cs)");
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
        public IEnumerator AChildTurnedOffIsOutOfTheBodyAsUnitysOwnIs()
        {
            var mine = GameObject.Find("Goalie").GetComponent<Goalie2D>();
            var theirs = GameObject.Find("UnityGoalie").GetComponent<UnityGoalie2D>();
            var goal = GameObject.Find("Goal").GetComponent<Goal2D>();
            var unitysGoal = GameObject.Find("UnityGoal").GetComponent<UnityGoal2D>();
            Assert.IsFalse(mine.spare.activeSelf, "the spare is saved off");
            // Which of its objects are on in Unity at each side's own 13th step (Unity's side starts first)
            string my = null, their = null;
            string On(params GameObject[] objects) => string.Join(" ", System.Linq.Enumerable.Select(objects, o => o.name + (o.activeSelf ? " on" : " off")));
            bool Seen()
            {
                if (my == null && mine.ticks >= 13) my = $"at {mine.ticks}: " + On(mine.stick, mine.pad, mine.sign, mine.panel);
                if (their == null && theirs.ticks >= 13) their = $"at {theirs.ticks}: " + On(theirs.stick, theirs.pad, theirs.sign, theirs.panel);
                return mine.ticks > 22 && theirs.ticks > 22;
            }
            Time.captureDeltaTime = Time.fixedDeltaTime; // One step a frame, so each count is seen
            try
            {
                yield return Until(Seen, 60, "22 steps of each side");
            }
            finally
            {
                Time.captureDeltaTime = 0;
            }
            Debug.Log($"[measured] the simulation's {my}; Unity's {their}");
            Assert.AreEqual("at 13: UnityStick on UnityPad off UnitySign off UnityPanel off", their, "Unity's own objects");
            Assert.AreEqual("at 13: Stick on Pad off Sign off Panel off", my, "the simulation's: a sign with nothing on it and a UI panel too");
            Assert.IsTrue(mine.pad.activeInHierarchy && mine.spare.activeInHierarchy, "the pad and the spare are on");
            for (var i = 0; i < 4; i++)
                Debug.Log($"[measured] {i}: the simulation's center {mine.centers[i]:0.000} mass {mine.masses[i]:0.00} met {mine.met[i]}, Unity's center {theirs.centers[i]:0.000} mass {theirs.masses[i]:0.00} met {theirs.met[i]}");
            Debug.Log($"[measured] the trigger: the simulation's {goal.enters} in and {goal.exits} out, Unity's {unitysGoal.enters} in and {unitysGoal.exits} out");
            CollectionAssert.AreEqual(new[] { 7, 1, 3, 15 }, theirs.met, "Unity's own");
            CollectionAssert.AreEqual(theirs.met, mine.met, "a ray meets the colliders whose objects are on");
            for (var i = 0; i < 4; i++)
            {
                Assert.AreEqual(theirs.centers[i], mine.centers[i], 0.01f, $"the center of mass, {i}");
                Assert.AreEqual(theirs.masses[i], mine.masses[i], 0.01f, $"the mass, {i}");
            }
            Assert.AreEqual((2, 1), (unitysGoal.enters, unitysGoal.exits), "2D's physics tells a trigger of what leaves as an object goes off");
            Assert.AreEqual((unitysGoal.enters, unitysGoal.exits), (goal.enters, goal.exits), "...and the simulation's as Unity's");
        }
    }
}
#endif
