// A runner that waits for its network (PurrNet's server starting, its client connecting: PurrRunner.waiting) runs no
// game, and the scene's objects the match will take aren't Unity's physics' to move meanwhile: a body of the match is
// the package's PurrRigidbody, which Unity's physics has no body for. What isn't the match's (a Rigidbody a script
// made, the crate's) is Unity's, whose physics steps as the project has it, before the game runs and while it does:
// the runner holds nothing and sets nothing of it. The network here is a component beside the runner that says when
// the game starts, as PurrNet's connection does.

using System;
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Yard.Tests
{
    public class WaitingTests
    {
        const string Scene = "Assets/Scenes/Physics.unity";

        // A network that carries nothing and says when the game starts: nothing while `start` is null, then alone
        sealed class Late : MonoBehaviour, IPurrNetwork, IPurrNetworkStart
        {
            public string start;
            public int Datagram => 0;
            public void BeforeFrame(PurrRunner runner) { }
            public void AfterFrame(PurrRunner runner) { }
            public void Stop(PurrRunner runner) { }
            public string Start => start;
        }

        GameObject purr, own;

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (purr != null) Object.Destroy(purr);
            if (own != null) Object.Destroy(own);
            yield return null;
        }

        static bool Shown(GameObject item) => item.TryGetComponent<PurrEntity>(out var view) && view.showing;

        [UnityTest, Timeout(120000)]
        public IEnumerator ABodyOfTheMatchStaysWhileTheRunnerWaitsForItsNetwork()
        {
            yield return SceneManager.LoadSceneAsync(Scene, LoadSceneMode.Single);
            var ball = GameObject.Find("Ball");
            var crate = GameObject.Find("Crate");
            Assert.IsNotNull(ball, "the Physics scene has a Ball (Assets/Editor/Setup.cs)");
            Assert.IsNotNull(crate, "...and a Crate that UnityOnlyPhysics keeps Unity's");
            Assert.IsNull(ball.GetComponent<Rigidbody>(), "the ball's body is the package's: Unity's physics has none for it");
            Assert.IsNotNull(ball.GetComponent<PurrNet.Cheetah.PurrRigidbody>());
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            var mode = Physics.simulationMode;
            Assert.AreNotEqual(SimulationMode.Script, mode, "the project's own physics steps by itself");
            // A Rigidbody a script made, in the air and away from the rest: no object of the match
            own = new GameObject("Own");
            own.transform.position = new Vector3(200, 30, 200);
            own.AddComponent<Rigidbody>();

            purr = new GameObject("Purr");
            purr.SetActive(false);
            var late = purr.AddComponent<Late>();
            var runner = purr.AddComponent<PurrRunner>();
            purr.SetActive(true);
            Assert.AreSame(late, runner.network, "the network beside the runner is its own");
            Assert.IsTrue(runner.waiting, "the network says nothing starts: the runner waits");
            Assert.IsFalse(runner.running);
            Assert.IsFalse(crate.GetComponent<Rigidbody>().isKinematic, "the crate is Unity's own, and left so");
            Assert.AreEqual(mode, Physics.simulationMode, "Unity's physics is as the project has it while no game runs");

            var at = ball.transform.position;
            var until = Time.time + 1;
            while (Time.time < until) yield return new WaitForFixedUpdate();
            Assert.IsTrue(runner.waiting);
            Assert.IsFalse(Shown(ball), "no object shows an entity while the runner waits");
            Assert.AreEqual(at, ball.transform.position, "Unity's physics moved the match's ball nowhere in a second of its steps");
            Assert.Less(own.transform.position.y, 28f, "...and moved what isn't the match's as it does");
            Debug.Log($"[measured] a second of a runner waiting for its network, Unity {Application.unityVersion}: the match's Ball stayed at {at}, " +
                      $"a Rigidbody a script made fell from y 30 to y {own.transform.position.y:0.00} (Physics.simulationMode {Physics.simulationMode})");

            // The network says the game starts: it does, with the ball where the scene has it, and the match moves it
            late.start = "--start";
            var started = Time.realtimeSinceStartup;
            while (!(runner.running && Shown(ball)))
            {
                if (Time.realtimeSinceStartup - started > 60) Assert.Fail("Waited 60 seconds for the game to start and show the ball");
                yield return null;
            }
            Assert.IsFalse(runner.waiting);
            Assert.AreEqual(mode, Physics.simulationMode, "Unity's physics steps as the project has it while the game runs too");
            var fell = own.transform.position.y;
            for (var i = 0; i < 10; i++) yield return new WaitForFixedUpdate();
            Assert.Less(own.transform.position.y, fell, "...and goes on moving what isn't the match's");
            Assert.Greater(ball.transform.position.y, at.y - 1, "the match starts the ball where the scene has it");
            started = Time.realtimeSinceStartup;
            while (ball.transform.position.y > at.y - 2)
            {
                if (Time.realtimeSinceStartup - started > 30) Assert.Fail($"the match's ball didn't fall 2 m in 30 seconds; it's at {ball.transform.position}");
                yield return null;
            }
        }
    }
}
