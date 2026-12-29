// A match ends though others' code throws as it does: the runner tells a network and a spawner of the game's own that it
// is over, and what they throw is in the Console. The library that runs the game has one at a time and stays loaded in
// the editor, so a game left running by such an exception had every later Play refused until Unity was restarted, with
// "the game didn't start. See the errors above in the Console." and none above it.

using System;
using System.Collections;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Yard.Tests
{
    public class EndsTests
    {
        const string Scene = "Assets/Scenes/Physics.unity";

        // A network that carries nothing, starts the game alone, and throws as the match lets go of a view and as it ends
        sealed class Throws : MonoBehaviour, IPurrNetwork, IPurrNetworkStart, IPurrNetworkViews
        {
            public string start = "--start";
            public int bound, unbound, stopped;
            public int Datagram => 0;
            public string Start => start;
            public void BeforeFrame(PurrRunner runner) { }
            public void AfterFrame(PurrRunner runner) { }
            public void Bound(PurrRunner runner, PurrEntity view) => bound++;

            public void Unbound(PurrRunner runner, PurrEntity view)
            {
                unbound++;
                throw new InvalidOperationException("the view's end");
            }

            public void Stop(PurrRunner runner)
            {
                stopped++;
                throw new InvalidOperationException("the network's end");
            }
        }

        GameObject purr;

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (purr != null) Object.Destroy(purr);
            yield return null;
        }

        static IEnumerator Until(Func<bool> done, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > 60) Assert.Fail($"Waited 60 seconds for {what}");
                yield return null;
            }
        }

        static bool Shown(string name) => GameObject.Find(name).TryGetComponent<PurrEntity>(out var view) && view.showing;

        Throws MakeThrowing(string start)
        {
            purr = new GameObject("Purr");
            purr.SetActive(false);
            var network = purr.AddComponent<Throws>();
            network.start = start;
            purr.AddComponent<PurrRunner>();
            purr.SetActive(true);
            return network;
        }

        [UnityTest, Timeout(180000)]
        public IEnumerator AMatchWhoseEndThrowsLeavesTheNextOneFreeToStart()
        {
            yield return SceneManager.LoadSceneAsync(Scene, LoadSceneMode.Single);
            var network = MakeThrowing("--start");
            var runner = purr.GetComponent<PurrRunner>();
            yield return Until(() => runner.running && Shown("Ball") && network.bound > 1, "the match to start and show the ball");

            // Each view's exception, and the network's after them: none keeps the rest from ending
            var views = network.bound - network.unbound;
            for (var i = 0; i < views; i++) LogAssert.Expect(LogType.Exception, new Regex("the view's end"));
            LogAssert.Expect(LogType.Exception, new Regex("the network's end"));
            runner.enabled = false;
            Assert.AreEqual(network.bound, network.unbound, "the network is told of every view the match lets go of, though each of its answers throws");
            Assert.AreEqual(1, network.stopped, "...and that the match is over");
            Assert.IsFalse(runner.running);
            Object.Destroy(purr);
            yield return null;

            // The next match starts, in the same library
            yield return SceneManager.LoadSceneAsync(Scene, LoadSceneMode.Single);
            var next = Runners.Make();
            purr = next.gameObject;
            Assert.IsTrue(next.running, "the next match starts: the one before it ended, exceptions and all");
            yield return Until(() => Shown("Ball"), "the next match to show the ball");
        }

        [UnityTest, Timeout(180000)]
        public IEnumerator ARunnerThatOnlyWaitedGivesWayThoughItsNetworkThrows()
        {
            yield return SceneManager.LoadSceneAsync(Scene, LoadSceneMode.Single);
            var network = MakeThrowing(null);
            Assert.IsTrue(purr.GetComponent<PurrRunner>().waiting, "the network says nothing starts: the runner waits");
            LogAssert.Expect(LogType.Exception, new Regex("the network's end"));
            purr.GetComponent<PurrRunner>().enabled = false; // Off, and still there
            Assert.AreEqual(1, network.stopped);
            var waited = purr;
            var next = Runners.Make();
            purr = next.gameObject;
            yield return null;
            Object.Destroy(waited);
            Assert.IsTrue(next != null && next.running, "the next runner takes over: the one that waited is no longer the game's");
            yield return Until(() => Shown("Ball"), "the match to show the ball");
        }
    }
}
