// The scenes are opened by their path, as an editor can
#if UNITY_EDITOR
using System;
using System.Collections;
using System.Collections.Generic;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.AI;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

// What simulated code is told of the baked NavMeshes, beside what Unity says of the same NavMeshes in the same scene
public class NavigationTests
{
    static IEnumerator Until(Func<bool> so, string what)
    {
        for (var until = Time.realtimeSinceStartup + 30; !so();)
        {
            if (Time.realtimeSinceStartup > until) Assert.Fail("waited for " + what + ": " + PurrRunner.current?.message);
            yield return null;
        }
    }

    static Asker asker;

    static IEnumerator Plays(string scene)
    {
        if (PurrRunner.current != null) Object.DestroyImmediate(PurrRunner.current.gameObject);
        yield return EditorSceneManager.LoadSceneAsyncInPlayMode($"Assets/Scenes/{scene}.unity", new LoadSceneParameters(LoadSceneMode.Single));
        asker = GameObject.Find("Asker").GetComponent<Asker>();
        yield return Until(() => asker.answered && asker.nearest.Count == asker.from.Count, "the answers");
    }

    static float Price(NavMeshHit on)
    {
        var area = 0;
        while (on.mask >> area != 1) area++;
        return NavMesh.GetAreaCost(area);
    }

    // What walking the path costs: each tenth of a meter by the area it's in, as Unity says, and on the edge between two by the
    // cheaper (a path round the mud goes along its edge, which Unity gives either's)
    static float Cost(IReadOnlyList<Vector3> corners, NavMeshQueryFilter filter)
    {
        var cost = 0f;
        for (var i = 1; i < corners.Count; i++)
        {
            var length = Vector3.Distance(corners[i - 1], corners[i]);
            var steps = Mathf.CeilToInt(length * 10);
            for (var k = 0; k < steps; k++)
            {
                var at = Vector3.Lerp(corners[i - 1], corners[i], (k + 0.5f) / steps);
                Assert.IsTrue(NavMesh.SamplePosition(at, out var on, 2, filter), $"the path is on the ground, {corners[i - 1]} to {corners[i]}");
                // (Above or below it where the ground bends between two corners)
                Assert.Less(Apart(at, on.position), 0.1f, $"the path is on the ground at {at}, not beside it at {on.position}");
                var beside = new NavMeshQueryFilter { agentTypeID = filter.agentTypeID, areaMask = filter.areaMask & ~on.mask };
                var price = Price(on);
                if (NavMesh.SamplePosition(on.position, out var other, 0.02f, beside)) price = Mathf.Min(price, Price(other));
                cost += length / steps * price;
            }
        }
        return cost;
    }

    static int AgentType(string name)
    {
        for (var i = 0; i < NavMesh.GetSettingsCount(); i++)
            if (NavMesh.GetSettingsNameFromID(NavMesh.GetSettingsByIndex(i).agentTypeID) == name) return NavMesh.GetSettingsByIndex(i).agentTypeID;
        throw new Exception($"the project has no agent type {name}");
    }

    // Each walk gets there where Unity's does, and costs no more than it but for a twentieth: which way round something is the
    // cheaper is a guess of either search
    static void SameWalks(string what, NavMeshQueryFilter filter, List<int> statuses, List<Vector3> corners, List<int> ends)
    {
        var path = new NavMeshPath();
        // (Unity's own calls go by the project's costs, but not one with a filter, which has its own)
        for (var area = 0; area < 32; area++) filter.SetAreaCost(area, NavMesh.GetAreaCost(area));
        int complete = 0;
        float ours = 0, unitys = 0;
        for (var i = 0; i < asker.from.Count; i++)
        {
            NavMesh.SamplePosition(asker.from[i], out var a, 100, filter);
            NavMesh.SamplePosition(asker.to[i], out var b, 100, filter);
            NavMesh.CalculatePath(a.position, b.position, filter, path);
            var walk = $"{what}, walk {i}, {asker.from[i]} to {asker.to[i]}";
            Assert.AreEqual((int)path.status, statuses[i], $"{walk}: whether it gets there");
            if (path.status != NavMeshPathStatus.PathComplete) continue;
            var first = i == 0 ? 0 : ends[i - 1];
            float cost = Cost(corners.GetRange(first, ends[i] - first), filter), theirs = Cost(path.corners, filter);
            Assert.LessOrEqual(cost, theirs * 1.05f + 0.05f, $"{walk}: what it costs, and Unity's");
            complete++;
            ours += cost;
            unitys += theirs;
        }
        Debug.Log($"[measured] {what}: {complete} of {asker.from.Count} walks get there, {ours:0.0} in all, Unity's {unitys:0.0}");
        Assert.Greater(complete, asker.from.Count / 4, $"{what}: many walks get there, or nothing was tried");
        Assert.LessOrEqual(ours, unitys * 1.01f, $"{what}: all the walks together");
    }

    // Seen from above
    static float Apart(Vector3 a, Vector3 b) => new Vector2(a.x - b.x, a.z - b.z).magnitude;

    static void SameRays(string what)
    {
        var filter = new NavMeshQueryFilter { agentTypeID = 0, areaMask = NavMesh.AllAreas };
        var stopped = 0;
        for (var i = 0; i < asker.from.Count; i++)
        {
            var ray = $"{what}, ray {i}, {asker.from[i]} to {asker.to[i]}";
            // (Where its end is on the NavMesh's very edge, one says it got there and the other that the edge stopped it there)
            var hits = NavMesh.Raycast(asker.from[i], asker.to[i], out var hit, filter) && Apart(hit.position, asker.to[i]) > 0.001f;
            Assert.AreEqual(hits, asker.blocked[i] && Apart(asker.stops[i], asker.to[i]) > 0.001f, $"{ray}: whether something stops it (Unity's at {hit.position}, distance {hit.distance}, normal {hit.normal})");
            if (hits)
            {
                stopped++;
                Assert.Less(Apart(asker.stops[i], hit.position), 0.05f, $"{ray}: where ({asker.stops[i]}, and Unity's {hit.position})");
            }
            Assert.IsTrue(NavMesh.SamplePosition(asker.to[i] + Vector3.up, out var near, 100, filter));
            // (Unity's heights are of a finer mesh than the triangles it gives: within a voxel, a third of the agent's radius. And
            // it takes the ground straight below over nearer ground beside it, up to a step up)
            var ours = Vector3.Distance(asker.nearest[i], asker.to[i] + Vector3.up);
            Assert.LessOrEqual(ours, near.distance + 0.17f, $"{ray}: the ground nearest a meter above its end ({asker.nearest[i]}, and Unity's {near.position})");
            Assert.IsTrue(NavMesh.SamplePosition(asker.nearest[i], out _, 0.17f, filter), $"{ray}: the ground nearest a meter above its end is ground ({asker.nearest[i]})");
        }
        Assert.Greater(stopped, 5, "some rays meet a wall");
        Assert.IsTrue(asker.found);
    }

    [UnityTest]
    public IEnumerator SurfacesAnswerAsUnitysDo()
    {
        yield return Plays("Navigation");
        SameWalks("Humanoid", new NavMeshQueryFilter { agentTypeID = 0, areaMask = NavMesh.AllAreas }, asker.statuses, asker.corners, asker.ends);
        SameWalks("Humanoid out of the mud", new NavMeshQueryFilter { agentTypeID = 0, areaMask = ~Asker.Mud }, asker.dryStatuses, asker.dryCorners, asker.dryEnds);
        SameWalks("Large", new NavMeshQueryFilter { agentTypeID = AgentType("Large"), areaMask = NavMesh.AllAreas }, asker.largeStatuses, asker.largeCorners, asker.largeEnds);
        SameRays("Level");
        // The project has its match's settings in Project Settings, and none in code
        Assert.AreEqual(250, asker.rewind, "Max rewind, from ProjectSettings/PurrCheetahMatch.asset");
    }

    [UnityTest]
    public IEnumerator APrefabsNavMeshIsWalkedWhereTheMatchSpawnsIt()
    {
        yield return Plays("Navigation");
        Island island = null;
        yield return Until(() => (island = Object.FindAnyObjectByType<Island>()) != null && island.ticks > 1, "the island");
        yield return null;
        Assert.AreEqual((int)NavMeshPathStatus.PathComplete, asker.onIsland, "the path across the island");
        Vector3 from = asker.islandAt + new Vector3(-3, 0, 0), to = asker.islandAt + new Vector3(3, 0, 0);
        var path = new NavMeshPath();
        Assert.IsTrue(NavMesh.CalculatePath(from, to, NavMesh.AllAreas, path), "Unity's NavMesh is where its object is shown");
        Assert.Greater(asker.islandCorners.Count, 2, "it goes round the rock");
        var filter = new NavMeshQueryFilter { agentTypeID = 0, areaMask = NavMesh.AllAreas };
        // (The rock is in the middle, so either side is a way round it, a little apart)
        Assert.AreEqual(Cost(path.corners, filter), Cost(asker.islandCorners, filter), 0.2f, "how long the path is, and Unity's");
    }

    [UnityTest]
    public IEnumerator ASceneTheOlderWindowBakedIsWalked()
    {
        yield return Plays("Older");
        SameWalks("the older window's", new NavMeshQueryFilter { agentTypeID = 0, areaMask = NavMesh.AllAreas }, asker.statuses, asker.corners, asker.ends);
        SameRays("the older window's");
        Assert.AreEqual((int)NavMeshPathStatus.PathInvalid, asker.largeStatuses[0], "no NavMesh here is Large's");
    }

}
#endif
