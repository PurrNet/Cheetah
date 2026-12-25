using System;
using System.Collections;
using System.IO;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;
using Session = PurrNet.Cheetah.Session;
using static ArchiveTests;

// Two batch editors share only rendezvous flags. All moves and inventory travel over the match.
public class CooperationTests
{
    static Depths Map => Object.FindAnyObjectByType<Depths>();
    static string Flag(string name) => Path.Combine(Environment.GetEnvironmentVariable("ARCHIVE_SYNC"), name);
    static void Signal(string name) => File.WriteAllText(Flag(name), "");
    static IEnumerator Await(string name) => Until(() => File.Exists(Flag(name)), name, 90);

    [UnityTest, Timeout(240000)]
    public IEnumerator SecondDiverReturnsToTheSameRoom()
    {
        string role = Environment.GetEnvironmentVariable("ARCHIVE_ROLE");
        if (role != "host" && role != "guest") Assert.Ignore("Run run.mjs --pair to start two editors");
        yield return SceneManager.LoadSceneAsync("Expedition");
        var runner = PurrRunner.current;
        yield return Until(() => runner.running && Map.amber != default, "solo start");
        string port = Environment.GetEnvironmentVariable("ARCHIVE_PORT");
        if (role == "host")
        {
            Object.FindAnyObjectByType<PurrNet.Transports.UDPTransport>().serverPort = ushort.Parse(port);
            Session.Open();
            yield return Until(() => runner.status.open != 0 && runner.room.Length > 0, "open");
            Signal("ready");
            yield return Until(() => Map.jade != default && Map.second == 7, "Jade takes bronze", 90);
            Assert.AreEqual(1, Map.bronze);
            Assert.AreEqual(0, Map.first);
            Signal("seen");
            yield return Until(() => Map.jade == default, "vacated seat");
            Map.Act(1);
            yield return Until(() => Map.first == 1, "Amber moves while alone");
            Signal("left");
            yield return Until(() => Map.jade != default && Map.second == 8, "move after rejoin", 90);
            Assert.AreEqual(1, Map.bronze);
            Assert.AreEqual(5, Map.turn);
            foreach (int i in new[] { 6, 7, 8 })
            {
                Map.Act(i);
                yield return Until(() => Map.first == i, $"Amber moves to {i}");
            }
            Assert.AreEqual(1, Map.linked);
            Assert.AreEqual(2, Map.tanks);
            Assert.AreEqual(3, Map.flares);
            yield return Until(() => Map.end == 1, "Jade extracts", 60);
            Assert.AreEqual(3, Map.bronze + Map.silver + Map.gold);
            Signal("done");
            yield return Await("ack");
        }
        else
        {
            IEnumerator Join()
            {
                Session.Join("127.0.0.1:" + port);
                yield return Until(() => runner.state == PurrSessionState.Connected && runner.status.server == 0 &&
                    Map != null && Map.jade != default && Map.jade == runner.PlayerOf(runner.status.player), "joined as Jade", 60);
            }
            yield return Await("ready");
            yield return Join();
            foreach (int i in new[] { 1, 6, 7 })
            {
                Map.Act(i);
                yield return Until(() => Map.second == i, $"Jade moves to {i}");
            }
            yield return Await("seen");
            Session.Leave();
            Session.Start();
            yield return Until(() => runner.status.server != 0 && runner.running, "solo after leaving");
            yield return Await("left");
            yield return Join();
            Assert.AreEqual(7, Map.second);
            Assert.AreEqual(1, Map.first);
            Assert.AreEqual(1, Map.bronze);
            Map.Act(8);
            yield return Until(() => Map.linked == 1, "both divers prime the pump");
            Assert.AreEqual(2, Map.tanks);
            foreach (int i in new[] { 13, 12, 13, 18, 19, 24 })
            {
                Map.Act(i);
                yield return Until(() => Map.second == i, $"Jade moves to {i}");
            }
            yield return Await("done");
            Assert.AreEqual(14, Map.turn);
            Assert.AreEqual(1, Map.end);
            Signal("ack");
        }
    }
}
