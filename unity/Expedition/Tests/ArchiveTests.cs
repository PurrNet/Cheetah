using System;
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

public class ArchiveTests
{
    [Test]
    public void EveryDiveIsConnectedAndTheHunterUsesDoors()
    {
        for (int seed = 1; seed <= 97; seed++)
        {
            for (int room = 0; room < 25; room++)
            {
                for (int goal = 0; goal < 25; goal++)
                {
                    int at = room;
                    for (int step = 0; at != goal && step < 25; step++)
                    {
                        int next = Archive.Chase(seed, at, goal);
                        if (!Archive.Passage(seed, at, next) || !Archive.Passage(seed, next, at))
                            Assert.Fail($"Dive {seed}: illegal chase from {at} to {next}");
                        at = next;
                    }
                    if (at != goal) Assert.Fail($"Dive {seed}: no route from {room} to {goal}");
                }
            }
        }
    }

    public static IEnumerator Until(Func<bool> done, string what, float seconds = 30)
    {
        float deadline = Time.realtimeSinceStartup + seconds;
        while (!done())
        {
            Assert.Less(Time.realtimeSinceStartup, deadline, what);
            yield return null;
        }
    }

    [UnityTest, Timeout(120000)]
    public IEnumerator CollectExtractAndRunOutOfAirOnTheNextDive()
    {
        yield return SceneManager.LoadSceneAsync("Expedition");
        var map = Object.FindAnyObjectByType<Depths>();
        yield return Until(() => map.amber != default, "Host takes Amber");
        Assert.AreEqual(7, map.seed);
        Assert.AreEqual(44, map.air);
        IEnumerator Act(int action)
        {
            int before = map.turn;
            map.Act(action);
            yield return Until(() => map.turn > before, $"Action {action} at turn {before}", 8);
            Assert.AreEqual(before + 1, map.turn);
        }

        // Send invalid actions before a valid one. Only the valid one can consume air.
        map.Act(24);
        map.Act(-1);
        map.Act(26);
        map.Dive();
        yield return Act(1);
        Assert.AreEqual(43, map.air);
        Assert.AreEqual(1, map.turn);
        yield return Act(2);
        Assert.AreNotEqual(24, map.hunter);
        foreach (int i in new[] { 3, 4, 3, 4 }) yield return Act(i);
        Assert.AreEqual(4, map.flares, "the locker is single-use");
        int paused = map.hunter;
        yield return Act(25);
        Assert.AreEqual(4, map.frozen);
        map.Act(25);
        yield return Act(9);
        Assert.AreEqual(3, map.flares);
        Assert.AreEqual(3, map.frozen);
        Assert.AreEqual(paused, map.hunter);
        int air = map.air;
        yield return Act(26);
        Assert.AreEqual(air + 7, map.air);
        Assert.AreEqual(0, map.tanks);
        foreach (int i in new[] { 8, 7, 6, 11, 12, 13, 18, 19, 24 }) yield return Act(i);
        Assert.AreEqual(3, map.bronze + map.silver + map.gold);
        Assert.AreEqual(1, map.end);
        map.Dive();
        yield return Until(() => map.seed == 8, "new layout");
        Assert.AreEqual(0, map.turn + map.bronze + map.silver + map.gold + map.locker);
        Assert.AreEqual(44, map.air);
        while (map.end == 0 && map.turn < 45) yield return Act(map.first == 0 ? 1 : 0);
        Assert.AreEqual(-1, map.end);
        Assert.Greater(map.hits, 0);
    }

    [UnityTearDown]
    public IEnumerator Close()
    {
        if (PurrRunner.current != null) Object.Destroy(PurrRunner.current.gameObject);
        Object.Destroy(GameObject.Find("Network"));
        yield return null;
    }
}
