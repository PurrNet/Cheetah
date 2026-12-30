#if UNITY_EDITOR
using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.AI;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

// The match's PurrNavMeshAgent beside Unity's NavMeshAgent, sent the same way over the same NavMesh, and what plain C# reads
// of the match's
public class AgentTests
{
    const float Tick = 1f / 60;

    static IEnumerator Until(Func<bool> so, string what)
    {
        for (var until = Time.realtimeSinceStartup + 60; !so();)
        {
            if (Time.realtimeSinceStartup > until) Assert.Fail("waited for " + what + ": " + PurrRunner.current?.message);
            yield return null;
        }
    }

    static IEnumerator Plays()
    {
        if (PurrRunner.current != null) Object.DestroyImmediate(PurrRunner.current.gameObject);
        yield return EditorSceneManager.LoadSceneAsyncInPlayMode("Assets/Scenes/Agents.unity", new LoadSceneParameters(LoadSceneMode.Single));
        yield return Until(() => PurrRunner.current != null && PurrRunner.current.running, "the match");
    }

    // What a walk cost, by the areas it went through: a metre of mud is five of the ground
    static float Cost(List<Vector3> walk)
    {
        var cost = 0f;
        for (var i = 1; i < walk.Count; i++)
        {
            var under = (walk[i - 1] + walk[i]) / 2 - Vector3.up;
            var area = NavMesh.SamplePosition(under, out var near, 1.5f, NavMesh.AllAreas) ? Mathf.RoundToInt(Mathf.Log(near.mask, 2)) : 0;
            cost += Vector3.Distance(walk[i - 1], walk[i]) * NavMesh.GetAreaCost(area);
        }
        return cost;
    }

    static Walker Named(string name) => GameObject.Find(name).GetComponent<Walker>();

    [UnityTest]
    public IEnumerator AnAgentWalksAsUnitysDoes()
    {
        yield return Plays();
        var walker = Named("Walker");
        // Unity's own, a tick a frame
        Time.captureDeltaTime = Tick;
        try
        {
            var theirs = new GameObject("Theirs");
            theirs.transform.position = walker.trail.Count > 0 ? walker.trail[0] : walker.transform.position;
            var agent = theirs.AddComponent<NavMeshAgent>();
            agent.baseOffset = 1;
            agent.angularSpeed = 360;
            agent.obstacleAvoidanceType = ObstacleAvoidanceType.NoObstacleAvoidance;
            var trail = new List<Vector3>();
            var legs = new List<int>();
            var arrived = new List<float>();
            var from = Time.time;
            for (var at = 0; at < walker.goals.Count;)
            {
                agent.SetDestination(walker.goals[at]);
                while (agent.pathPending) yield return null;
                trail.Add(theirs.transform.position);
                legs.Add(at);
                if (agent.remainingDistance <= 0.1f)
                {
                    arrived.Add(Time.time - from);
                    at++;
                    continue;
                }
                Assert.Less(Time.time - from, 120, "Unity's agent gets there");
                yield return null;
            }
            yield return Until(() => walker.arrived.Count == walker.goals.Count, "the match's agent");
            var checks = new List<Action>(); // (once every leg is measured and said)
            for (var i = 0; i < walker.goals.Count; i++)
            {
                var leg = i;
                float Took(List<float> times) => times[leg] - (leg == 0 ? 0 : times[leg - 1]);
                float ours = Took(walker.arrived), unitys = Took(arrived);
                var its = Enumerable.Range(0, trail.Count).Where(k => legs[k] == leg).Select(k => trail[k]).ToList();
                var mine = Enumerable.Range(0, walker.trail.Count).Where(k => walker.legs[k] == leg).Select(k => walker.trail[k]).ToList();
                var apart = mine.Max(at => its.Min(p => Vector3.Distance(p, at)));
                float costs = Cost(mine), unitysCosts = Cost(its);
                Debug.Log($"[measured] leg {leg}: {ours:0.00} s and {costs:0.0} of cost, Unity's {unitys:0.00} s and {unitysCosts:0.0}, and at most {apart:0.00} m beside where Unity's went");
                checks.Add(() =>
                {
                    Assert.AreEqual(unitys, ours, unitys * 0.05f + 0.25f, $"how long the walk to goal {leg} takes");
                    Assert.LessOrEqual(costs, unitysCosts * 1.02f + 0.1f, $"what the walk to goal {leg} costs");
                    // One way alone leads up the ramp to the first. To the others there are ways that cost about the same, and Unity's
                    // cuts a corner through mud as if that were ground
                    if (leg == 0) Assert.Less(apart, 1, "how far the walk up the ramp is from where Unity's goes");
                });
            }
            foreach (var check in checks) check();
        }
        finally
        {
            Time.captureDeltaTime = 0;
        }
    }

    // What a HUD or an animation script reads, and one that would send it
    [UnityTest]
    public IEnumerator PlainCSharpReadsTheMatchsAgent()
    {
        yield return Plays();
        var walker = Named("Walker");
        var agent = walker.GetComponent<PurrNavMeshAgent>();
        yield return Until(() => agent.velocity.magnitude > 3, "it walks");
        Assert.IsTrue(agent.isOnNavMesh);
        Assert.IsTrue(agent.hasPath);
        Assert.AreEqual(Navigation.PathStatus.Complete, agent.pathStatus);
        Assert.LessOrEqual(agent.velocity.magnitude, agent.speed + 0.01f);
        Assert.AreEqual(3.5f, agent.speed);
        Assert.AreEqual("", agent.agentType);
        Assert.AreEqual(50, agent.avoidancePriority);
        Assert.AreEqual(ObstacleAvoidanceType.HighQualityObstacleAvoidance, agent.obstacleAvoidanceType);
        Assert.AreEqual(10, Named("First").GetComponent<PurrNavMeshAgent>().avoidancePriority);
        Assert.Less(Vector3.Distance(agent.destination, walker.goals[walker.at]), 0.2f, "where it's going");
        Assert.Greater(agent.corners.Length, 1);
        var length = 0f;
        for (var i = 1; i < agent.corners.Length; i++) length += Vector3.Distance(agent.corners[i - 1], agent.corners[i]);
        Assert.AreEqual(length, agent.remainingDistance, 0.5f, "how far it has to go is its path's length");
        foreach (var set in new[] { "avoidancePriority", "obstacleAvoidanceType", "SetDestination" }) LogAssert.Expect(LogType.Error, new Regex(set));
        agent.avoidancePriority = 3;
        agent.obstacleAvoidanceType = ObstacleAvoidanceType.NoObstacleAvoidance;
        Assert.AreEqual(50, agent.avoidancePriority);
        Assert.AreEqual(ObstacleAvoidanceType.HighQualityObstacleAvoidance, agent.obstacleAvoidanceType);
        var before = agent.destination;
        agent.SetDestination(Vector3.zero);
        yield return null;
        Assert.Less(Vector3.Distance(before, agent.destination), 0.2f, "the match's agent goes on");
    }

    [UnityTest]
    public IEnumerator GroundMadeInCodeCarriesAnAgent()
    {
        yield return Plays();
        var rider = Named("Rider");
        var raft = GameObject.Find("Raft").GetComponent<Raft>();
        yield return Until(() => rider.arrived.Count == rider.goals.Count, "the rider");
        Assert.Greater(raft.transform.position.y, 4, "the raft rose");
        Assert.AreEqual(raft.transform.position.y + 1, rider.transform.position.y, 0.05f, "and the rider with it");
        // What the match's code has set since
        var agent = rider.GetComponent<PurrNavMeshAgent>();
        yield return Until(() => agent.avoidancePriority == 99, "it steps aside for everyone");
        Assert.AreEqual(ObstacleAvoidanceType.LowQualityObstacleAvoidance, agent.obstacleAvoidanceType);
    }

    // How near two came that were sent past each other, and how far each went aside
    static (float near, float one, float other) Passed(Walker one, Walker other)
    {
        float Aside(Walker of) => of.trail.Max(at => Mathf.Abs(at.z - of.trail[0].z));
        var near = Enumerable.Range(0, Mathf.Min(one.trail.Count, other.trail.Count)).Min(i => Vector3.Distance(one.trail[i], other.trail[i]));
        var (a, b) = (Aside(one), Aside(other));
        Debug.Log($"[measured] {one.name} and {other.name}: {near:0.00} m apart at the nearest, {a:0.00} and {b:0.00} m aside");
        return (near, a, b);
    }

    // Each is half a meter wide
    [UnityTest]
    public IEnumerator AgentsGoAroundEachOther()
    {
        yield return Plays();
        Walker left = Named("Left"), right = Named("Right"), first = Named("First"), second = Named("Second");
        yield return Until(() => new[] { left, right, first, second }.All(w => w.arrived.Count == 1), "all four");
        var (near, one, other) = Passed(left, right);
        Assert.Greater(near, 0.95f, "they don't stand in each other");
        Assert.Greater(one, 0.2f, "one goes aside");
        Assert.Greater(other, 0.2f, "and so does the other");
        (near, one, other) = Passed(first, second);
        Assert.Greater(near, 0.95f, "they don't stand in each other");
        Assert.Less(one, 0.01f, "the one with the lower number goes straight on");
        Assert.Greater(other, 0.9f, "and the other all the way around it");
    }
}
#endif
