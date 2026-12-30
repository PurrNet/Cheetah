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

// Unity's NavMeshObstacle in the match: a door that shuts and opens on whose way leads through it, a crate one goes around,
// and the same of an obstacle code makes, beside what Unity's own NavMesh has of them. And what Unity's own obstacles do, which
// the match's do as well
public class ObstacleTests
{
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
        yield return EditorSceneManager.LoadSceneAsyncInPlayMode("Assets/Scenes/Obstacles.unity", new LoadSceneParameters(LoadSceneMode.Single));
        yield return Until(() => PurrRunner.current != null && PurrRunner.current.running && Named("Guard").trail.Count > 5, "the match");
    }

    static Guard Named(string name) => GameObject.Find(name).GetComponent<Guard>();
    static PurrNavMeshAgent Agent(Guard of) => of.GetComponent<PurrNavMeshAgent>();
    static Vector3 InTheHouse(Vector3 at) => GameObject.Find("House").transform.InverseTransformPoint(at);

    // In its own room, whose doorway is at 0
    static Vector3 At(Guard of) => InTheHouse(of.transform.position - Vector3.up);
    static bool There(Guard of) => Vector3.Distance(of.transform.position - Vector3.up, of.goal) < 0.1f;

    static IEnumerator Stands(Guard who)
    {
        yield return Until(() => At(who).x > -4 && Agent(who).velocity.magnitude < 0.001f, who.name + " to stand");
    }

    // How near a crate it came, which lies as the house does, from the crate's side
    static float Clear(Guard who, Transform crate, Vector3 size)
    {
        var nearest = float.MaxValue;
        foreach (var at in who.trail)
        {
            var from = Quaternion.Inverse(crate.rotation) * (at - crate.position);
            nearest = Mathf.Min(nearest, new Vector2(Mathf.Max(Mathf.Abs(from.x) - size.x / 2, 0), Mathf.Max(Mathf.Abs(from.z) - size.z / 2, 0)).magnitude);
        }
        return nearest;
    }

    static float Length(Vector3[] corners) => Enumerable.Range(1, Mathf.Max(corners.Length - 1, 0)).Sum(i => Vector3.Distance(corners[i - 1], corners[i]));

    // Shut, each stands before their doorway, where Unity's own path ends too. Opened, one goes on by itself; one whose Auto
    // Repath is off as its code sends it again, `if (agent.isPathStale) agent.SetDestination(goal);`, and one once it's sent.
    // The first carries an obstacle on a child of its own, ahead of it all the way, and goes as it would without
    [UnityTest]
    public IEnumerator ADoorShutsTheWayUntilItOpens()
    {
        yield return Plays();
        Guard guard = Named("Guard"), asking = Named("Asking"), waiting = Named("Waiting");
        var all = new[] { guard, asking, waiting };
        foreach (var one in all) one.Go();
        foreach (var one in all) yield return Stands(one);
        foreach (var one in all)
        {
            Assert.AreEqual(-0.7f, At(one).x, 0.05f, $"{one.name} stands before the doorway, half its width off what's in it");
            Assert.IsFalse(Agent(one).isPathStale, one.name);
        }
        Assert.IsTrue(Agent(guard).autoRepath);
        Assert.IsFalse(Agent(asking).autoRepath);
        var unitys = new NavMeshPath();
        NavMesh.CalculatePath(guard.trail[0] - Vector3.up, guard.goal, NavMesh.AllAreas, unitys);
        Assert.AreEqual(NavMeshPathStatus.PathPartial, unitys.status, "Unity's own way is shut as well");
        Debug.Log($"[measured] the match's agent stands {Vector3.Distance(unitys.corners.Last(), guard.transform.position - Vector3.up):0.00} m from where Unity's way ends");
        Assert.Less(Vector3.Distance(unitys.corners.Last(), guard.transform.position - Vector3.up), 0.3f, "where Unity's way ends");

        var shield = guard.GetComponentInChildren<NavMeshObstacle>();
        LogAssert.Expect(LogType.Warning, new Regex("NavMeshObstacle was changed outside simulated code, so the match changed it back"));
        shield.enabled = false;
        yield return Until(() => shield.enabled, "the shield to be the match's");

        var doors = new[] { "Guard's door", "Asking's door" }.Select(name => GameObject.Find(name).GetComponent<Door>()).ToArray();
        Assert.IsTrue(doors[0].blocks.enabled);
        foreach (var door in doors) door.Push();
        GameObject.Find("Waiting's barrier").GetComponent<Barrier>().Lift();
        yield return Until(() => At(guard).x > 0 && At(asking).x > 0, "both who look again to go through");
        Assert.IsFalse(doors[0].blocks.enabled, "the door's own NavMeshObstacle is off, for a View to read and Unity's own agents to go through");
        var corners = Agent(guard).corners;
        NavMesh.CalculatePath(corners[0], guard.goal, NavMesh.AllAreas, unitys); // (it's shown a little behind where the match has it)
        Assert.AreEqual(NavMeshPathStatus.PathComplete, unitys.status);
        Debug.Log($"[measured] around the crate it's {Length(corners):0.00} m, and Unity's way is {Length(unitys.corners):0.00}");
        Assert.AreEqual(Length(unitys.corners), Length(corners), 0.3f, "how far it is around the crate, whose hole is a little larger in Unity");
        yield return Until(() => There(guard) && There(asking), "both at their goals");

        Assert.AreEqual(-0.7f, At(waiting).x, 0.05f, "one nobody sends again stands there");
        Assert.IsTrue(Agent(waiting).isPathStale, "and its path is known to be old");
        waiting.Go();
        yield return Until(() => There(waiting), "it goes once it's sent");
        foreach (var one in all)
        {
            var clear = Clear(one, GameObject.Find(one.name + "'s crate").transform, new Vector3(2, 2, 2));
            Debug.Log($"[measured] {one.name} went {clear:0.00} m beside the crate");
            Assert.Greater(clear, 0.45f, $"{one.name} goes around the crate");
            Assert.Less(clear, 0.7f, $"{one.name} goes around the crate alone, not the room");
        }
    }

    // Shut while someone is on their way through, there's no way from then on
    [UnityTest]
    public IEnumerator ADoorShutInTheirFace()
    {
        yield return Plays();
        var guard = Named("Guard");
        var door = GameObject.Find("Guard's door").GetComponent<Door>();
        door.Push();
        yield return Until(() => !door.blocks.enabled, "the door to open");
        guard.Go();
        yield return Until(() => At(guard).x > -6, "it's on its way");
        Assert.AreEqual(Navigation.PathStatus.Complete, Agent(guard).pathStatus);
        door.Push();
        yield return Until(() => Agent(guard).pathStatus == Navigation.PathStatus.Partial, "its way to be shut");
        yield return Stands(guard);
        Assert.AreEqual(-0.7f, At(guard).x, 0.05f, "it stands before the door");
    }

    // A crate that's made in the way is there from its first tick on, and its GameObject has the match's of it. What plain C#
    // changes of one isn't the match's: it's changed back, and said
    [UnityTest]
    public IEnumerator CratesMadeInTheWay()
    {
        yield return Plays();
        var waiting = Named("Waiting");
        var barrier = GameObject.Find("Waiting's barrier").GetComponent<Barrier>();
        barrier.Lift();
        var at = GameObject.Find("House").transform.TransformPoint(new Vector3(-4, 1, 24));
        barrier.Drop(at);
        yield return Until(() => GameObject.Find("Crate(Clone)") != null || GameObject.Find("Crate") != null, "the crate");
        var crate = GameObject.Find("Crate(Clone)") ?? GameObject.Find("Crate");
        yield return null;
        var its = crate.GetComponent<NavMeshObstacle>();
        Assert.AreEqual(new Vector3(1, 1, 1.5f), its.size);
        Assert.IsTrue(its.carving);
        waiting.Go();
        yield return Until(() => There(waiting), "it gets there");
        var clear = Clear(waiting, crate.transform, new Vector3(2, 2, 3));
        Debug.Log($"[measured] it went {clear:0.00} m beside the one that was dropped");
        Assert.Greater(clear, 0.45f);
        Assert.Less(clear, 0.7f);
        LogAssert.Expect(LogType.Warning, new Regex("NavMeshObstacle was changed outside simulated code, so the match changed it back"));
        its.enabled = false;
        yield return Until(() => its.enabled, "it's in the way again");
    }

    static bool Hole(Vector3 at) => !NavMesh.SamplePosition(at, out _, 0.3f, NavMesh.AllAreas);

    // What the match's obstacles do as Unity's: one that's turned on, made or told to carve cuts its hole at once, and doesn't
    // stand still for its Time To Stationary first. That's for one that moved, whose hole is gone until then
    [UnityTest]
    public IEnumerator UnitysOwnCutAtOnce()
    {
        EditorSceneManager.LoadSceneInPlayMode("Assets/Scenes/Older.unity", new LoadSceneParameters(LoadSceneMode.Single));
        yield return null;
        if (PurrRunner.current != null) Object.DestroyImmediate(PurrRunner.current.gameObject);
        NavMesh.RemoveAllNavMeshData();
        var sources = new List<NavMeshBuildSource> { new NavMeshBuildSource { shape = NavMeshBuildSourceShape.Box, size = new Vector3(20, 1, 20), transform = Matrix4x4.Translate(new Vector3(0, -0.5f, 0)) } };
        var floor = NavMesh.AddNavMeshData(NavMeshBuilder.BuildNavMeshData(NavMesh.GetSettingsByID(0), sources, new Bounds(Vector3.zero, new Vector3(40, 10, 40)), Vector3.zero, Quaternion.identity));
        Time.captureDeltaTime = 1f / 60;
        try
        {
            Vector3 one = new Vector3(5, 0, 5), other = new Vector3(-5, 0, -5);
            var obstacle = new GameObject("Unity's").AddComponent<NavMeshObstacle>();
            obstacle.size = new Vector3(3, 3, 3);
            obstacle.carving = true;
            obstacle.transform.position = one;
            Assert.AreEqual((0.1f, 0.5f, true), (obstacle.carvingMoveThreshold, obstacle.carvingTimeToStationary, obstacle.carveOnlyStationary));
            IEnumerator Frames(Func<bool> so, string what, int least, int most)
            {
                var frames = 0;
                for (; !so() && frames <= most; frames++) yield return null;
                Debug.Log($"[measured] {what}: {frames} frames");
                Assert.IsTrue(so() && frames >= least && frames <= most, $"{what}: after {frames} frames, not {least} to {most}");
            }
            yield return Frames(() => Hole(one), "one just made cuts", 0, 3);
            obstacle.enabled = false;
            yield return Frames(() => !Hole(one), "one turned off lets through", 0, 3);
            obstacle.enabled = true;
            yield return Frames(() => Hole(one), "one turned on cuts", 0, 3);
            obstacle.transform.position = other;
            yield return Frames(() => !Hole(one), "one that moves lets through", 0, 3);
            yield return Frames(() => Hole(other), "one that stands still again cuts", 25, 40);
            obstacle.carveOnlyStationary = false;
            obstacle.transform.position = one;
            yield return Frames(() => Hole(one), "one that carves as it moves cuts", 0, 3);
        }
        finally
        {
            Time.captureDeltaTime = 0;
            floor.Remove();
        }
    }

    // The one in code has the members and the defaults of Unity's, and one size whichever of them sets it
    [Test]
    public void TheObstacleInCodeIsAsUnitys()
    {
        var on = new GameObject("Unity's");
        try
        {
            var unitys = on.AddComponent<NavMeshObstacle>();
            var ours = new Navigation.Obstacle();
            void Same(string when)
            {
                Assert.AreEqual(unitys.enabled, ours.enabled, when);
                Assert.AreEqual(unitys.shape, ours.shape, when);
                Assert.AreEqual(unitys.center, ours.center, when);
                Assert.AreEqual(unitys.size, ours.size, when);
                Assert.AreEqual(unitys.radius, ours.radius, when);

                Assert.AreEqual(unitys.carving, ours.carving, when);
                Assert.AreEqual(unitys.carveOnlyStationary, ours.carveOnlyStationary, when);
                Assert.AreEqual(unitys.carvingMoveThreshold, ours.carvingMoveThreshold, when);
                Assert.AreEqual(unitys.carvingTimeToStationary, ours.carvingTimeToStationary, when);
            }
            Same("just made");
            unitys.size = ours.size = new Vector3(2, 4, 6);
            Same("a size");
            unitys.radius = ours.radius = 3;
            Same("a box's radius");
            unitys.height = ours.height = 8;
            Same("a box's height");
            unitys.shape = ours.shape = NavMeshObstacleShape.Capsule;
            unitys.radius = ours.radius = 2; // (Unity's is as large as one just made when its shape changes)
            unitys.height = ours.height = 6;
            Same("a capsule");
            Assert.AreEqual(6, ours.height); // (Unity's own says half of what it was set to, and its `size` all of it)
            unitys.center = ours.center = Vector3.up;
            unitys.carving = ours.carving = true;
            unitys.carveOnlyStationary = ours.carveOnlyStationary = false;
            unitys.carvingMoveThreshold = ours.carvingMoveThreshold = 1;
            unitys.carvingTimeToStationary = ours.carvingTimeToStationary = 2;
            unitys.enabled = ours.enabled = false;
            Same("all of them");
        }
        finally
        {
            Object.DestroyImmediate(on);
        }
    }
}
#endif
