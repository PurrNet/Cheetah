// The Hunts scene in a real match: the editor is a client of the project's dedicated server, built and run beside Play
// (StartFlagsTests.cs), and predicts only what the game's [ShouldPredict] methods say yes to (Assets/Game/Hunter.cs,
// Banner.cs). What a client predicts is ahead of what it only shows as the server confirmed it.
// The scene is not in Build Settings, so it is opened by its path, which an editor does and a player doesn't: this is an
// editor's test.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Net;
using System.Net.Sockets;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Identities.Tests
{
    public class ShouldPredictTests
    {
        PurrRunner runner;

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static IEnumerator Until(Func<bool> done, float seconds, Func<string> what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what()}");
                yield return null;
            }
        }

        static ushort FreePort()
        {
            using var socket = new UdpClient(new IPEndPoint(IPAddress.Loopback, 0));
            return (ushort)((IPEndPoint)socket.Client.LocalEndPoint).Port;
        }

        static T Named<T>(string name) where T : Component
        {
            var one = GameObject.Find(name);
            Assert.IsNotNull(one, $"the Hunts scene has {name}");
            return one.GetComponent<T>();
        }

        [UnityTest, Timeout(600000)]
        public IEnumerator AClientPredictsWhatTheGameSaysYesTo()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode("Assets/Scenes/Hunts.unity", new LoadSceneParameters(LoadSceneMode.Single));
            var eye = new GameObject("Camera", typeof(Camera)) { tag = "MainCamera" };
            eye.transform.position = new Vector3(-5, 0, 0);

            var made = new GameObject("Purr");
            made.SetActive(false);
            runner = made.AddComponent<PurrRunner>();
            runner.hostingMode = PurrHostingMode.DedicatedServer;
            runner.startServerFlags = runner.startClientFlags = PurrStartFlags.Editor;
            runner.relay = "ws://127.0.0.1:9"; // Nobody runs it: the match needs none
            runner.port = FreePort();
            made.SetActive(true);
            Assert.IsTrue(runner.running, runner.message);

            Hunter mine = Named<Hunter>("Mine"), nobodys = Named<Hunter>("Nobodys");
            Banner left = Named<Banner>("Left"), right = Named<Banner>("Right");
            string Ticks() => $"mine {mine.tick}, nobody's {nobodys.tick}, left {left.tick}, right {right.tick}; {runner.state}, {runner.message}";
            yield return Until(() => runner.state == PurrSessionState.Connected && runner.status.verifiedTick > 5, 60, () => $"to be in the server's match: {Ticks()}");
            Assert.AreEqual(0, runner.status.server, "the server runs the match, not this game");
            yield return Until(() => mine.tick > nobodys.tick && left.tick > nobodys.tick, 30, () => $"what the game says yes to to be ahead: {Ticks()}");
            Assert.AreEqual((ulong)runner.status.player, (ulong)mine.target.id, "it goes after this player");
            for (var i = 0; i < 60; i++)
            {
                Assert.AreEqual(nobodys.tick, right.tick, $"neither is predicted: {Ticks()}");
                Assert.AreEqual(mine.tick, left.tick, $"both are predicted: {Ticks()}");
                Assert.GreaterOrEqual(mine.tick, nobodys.tick, Ticks());
                yield return null;
            }

            // The camera goes to the other side: that Banner is predicted, and after a moment this one no more
            eye.transform.position = new Vector3(5, 0, 0);
            yield return Until(() => right.tick > left.tick, 30, () => $"the right one to be predicted in the left one's place: {Ticks()}");
            Assert.AreEqual(mine.tick, right.tick, Ticks());
            Assert.AreEqual(nobodys.tick, left.tick, Ticks());
        }
    }
}
#endif
