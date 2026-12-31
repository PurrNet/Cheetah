#if UNITY_EDITOR
using System;
using System.Collections;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using Unity.AI.Navigation;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.AI;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

#pragma warning disable CS0618 // Unity's older OffMeshLink, which scenes still have

// Unity's NavMeshLink in the match, its older OffMeshLink and the links a NavMesh is baked with: who crosses one by themselves,
// who leaps over it, and who's on their way to one that's switched off, with what a View or a HUD reads of each
public class LinkTests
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
        yield return EditorSceneManager.LoadSceneAsyncInPlayMode("Assets/Scenes/Links.unity", new LoadSceneParameters(LoadSceneMode.Single));
        yield return Until(() => PurrRunner.current != null && PurrRunner.current.running && Named("Crosser").trail.Count > 5, "the match");
    }

    static Guard Named(string name) => GameObject.Find(name).GetComponent<Guard>();
    static PurrNavMeshAgent Agent(Component of) => of.GetComponent<PurrNavMeshAgent>();
    static bool There(Guard of) => Vector3.Distance(of.transform.position - Vector3.up, of.goal) < 0.1f;

    // Along its own lane, whose gap is from -2 to 2
    static float Along(Component of) => GameObject.Find("Yard").transform.InverseTransformPoint(of.transform.position).x;
    static float Length(Vector3[] corners) => Enumerable.Range(1, Mathf.Max(corners.Length - 1, 0)).Sum(i => Vector3.Distance(corners[i - 1], corners[i]));

    // (Unity's NavMeshLink has neither `activated` nor `occupied` before Unity 6)
#if UNITY_6000_0_OR_NEWER
    static bool Down(NavMeshLink of) => of.activated;
    static void Turn(NavMeshLink of, bool on) => of.activated = on;
    static void Occupied(bool expected, NavMeshLink of, string what) => Assert.AreEqual(expected, of.occupied, what);
#else
    static bool Down(NavMeshLink of) => of.enabled;
    static void Turn(NavMeshLink of, bool on) => of.enabled = on;
    static void Occupied(bool expected, NavMeshLink of, string what) { }
#endif

    static void Near(Vector3 expected, Vector3 at, float by, string what) => Assert.Less(Vector3.Distance(expected, at), by, $"{what}: {at}, not {expected}");

    // Over a NavMeshLink and over an OffMeshLink, in a line and at its own speed
    [UnityTest]
    public IEnumerator OneCrossesByItself()
    {
        yield return Plays();
        foreach (var (name, on) in new[] { ("Crosser", "Plank"), ("Oldtimer", "Older") })
        {
            var guard = Named(name);
            var agent = Agent(guard);
            var link = GameObject.Find(on).GetComponent<NavMeshLink>();
            var older = GameObject.Find(on).GetComponent<OffMeshLink>();
            void Busy(bool expected)
            {
                if (link != null) Occupied(expected, link, name);
                else Assert.AreEqual(expected, older.occupied, name);
            }
            Vector3 start = link != null ? link.transform.TransformPoint(link.startPoint) : older.startTransform.position;
            Vector3 end = link != null ? link.transform.TransformPoint(link.endPoint) : older.endTransform.position;
            Assert.IsFalse(agent.isOnOffMeshLink || agent.currentOffMeshLinkData.valid || agent.nextOffMeshLinkData.valid, name);
            Busy(false);
            guard.Go();
            var from = guard.trail.Count;
            yield return Until(() => agent.hasPath && Along(guard) > -8, name + " to walk");
            Assert.AreEqual(Navigation.PathStatus.Complete, agent.pathStatus, name);
            var next = agent.nextOffMeshLinkData;
            Assert.IsTrue(next.valid && next.activated, name);
            Near(start, next.startPos, 0.01f, name);
            Near(end, next.endPos, 0.01f, name);
            var unitys = new NavMeshPath();
            var corners = agent.corners;
            NavMesh.CalculatePath(corners[0], guard.goal, NavMesh.AllAreas, unitys);
            Debug.Log($"[measured] {name} has {Length(corners):0.00} m to go ({agent.remainingDistance:0.00}), and Unity's way is {Length(unitys.corners):0.00}");
            Assert.AreEqual(NavMeshPathStatus.PathComplete, unitys.status, name + ": Unity's own way is over it too");
            Assert.AreEqual(Length(unitys.corners), Length(corners), 0.3f, name);
            Assert.AreEqual(Length(corners), agent.remainingDistance, 0.3f, name);
            yield return Until(() => agent.isOnOffMeshLink, name + " to be on the link");
            var data = agent.currentOffMeshLinkData;
            Assert.IsTrue(data.valid && data.activated && !agent.nextOffMeshLinkData.valid, name);
            Assert.AreEqual(OffMeshLinkType.LinkTypeManual, data.linkType, name);
            Assert.AreSame(link, data.owner, name);
            Near(end, data.endPos, 0.01f, name);
            Busy(true);
            yield return Until(() => There(guard), name + " to get there");
            Assert.IsFalse(agent.isOnOffMeshLink, name);
            Busy(false);
            var fastest = Enumerable.Range(from, guard.trail.Count - from).Max(i => Vector3.Distance(guard.trail[i - 1], guard.trail[i])) * 60;
            Debug.Log($"[measured] {name} went {fastest:0.00} m/s at most");
            Assert.Less(fastest, agent.speed * 1.1f, name);
        }
    }

    // ...and in a way of its own, `Leaper.Leap`
    [UnityTest]
    public IEnumerator OneLeaps()
    {
        yield return Plays();
        var leaper = GameObject.Find("Leaper").GetComponent<Leaper>();
        var agent = Agent(leaper);
        var link = GameObject.Find("Ledge").GetComponent<NavMeshLink>();
        Assert.IsFalse(agent.autoTraverseOffMeshLink);
        leaper.Go();
        yield return Until(() => agent.isOnOffMeshLink, "the leap");
        Assert.AreSame(link, agent.currentOffMeshLinkData.owner);
        Occupied(true, link, "while it leaps");
        yield return Until(() => Vector3.Distance(leaper.transform.position - Vector3.up, leaper.goal) < 0.1f, "the other side");
        Assert.AreEqual(1, leaper.leaps);
        Assert.IsTrue(leaper.last.valid && leaper.last.activated, "the link it was on, which its code kept");
        Assert.AreSame(link, leaper.last.owner);
        Near(link.transform.TransformPoint(link.endPoint), leaper.last.endPos, 1, "its end, across its width");
        Occupied(false, link, "once it's over");
        var high = leaper.trail.Max(at => at.y) - leaper.goal.y - 1;
        Debug.Log($"[measured] it leaped {high:0.00} m high");
        Assert.AreEqual(2, high, 0.15f);
    }

    // The bridge is pulled up while they are on their way to it, and let down again. Its second link is another's of the match,
    // and is on its own component all the same
    [UnityTest]
    public IEnumerator ABridgeIsPulledUpOnTheWay()
    {
        yield return Plays();
        var bridge = GameObject.Find("Bridge").GetComponent<Bridge>();
        Guard walker = Named("Walker"), second = Named("Second");
        walker.Go();
        second.Go();
        yield return Until(() => Along(walker) > -8 && Along(second) > -8, "both to walk");
        Assert.AreEqual(Navigation.PathStatus.Complete, Agent(walker).pathStatus);
        Assert.AreEqual(Navigation.PathStatus.Complete, Agent(second).pathStatus);
        Assert.AreSame(bridge.link, Agent(walker).nextOffMeshLinkData.owner);
        Assert.AreSame(bridge.other, Agent(second).nextOffMeshLinkData.owner);
        bridge.Pull();
        yield return Until(() => !Down(bridge.link) && !Down(bridge.other), "each link's own component to be off");
        yield return Until(() => Agent(walker).pathStatus == Navigation.PathStatus.Partial && Agent(second).pathStatus == Navigation.PathStatus.Partial, "neither to have a way over");
        foreach (var one in new[] { walker, second })
        {
            yield return Until(() => !Agent(one).hasPath && Agent(one).velocity.magnitude < 0.001f, one.name + " to stand");
            Assert.AreEqual(-2.5f, Along(one), 0.2f, one.name + " stands at the edge");
        }
#if UNITY_6000_0_OR_NEWER
        Assert.IsTrue(bridge.link.enabled);
#endif
        Assert.AreEqual(1, bridge.ropes.Count);
        var rope = bridge.ropes[0];
        Assert.AreEqual((Vector3.zero, Vector3.up * 9, 3f, "Large"), (rope.startPoint, rope.endPoint, rope.costModifier, rope.agentType), "one that code made and kept");
        Assert.IsTrue(rope.enabled && !rope.activated && rope.bidirectional && rope.startTransform == null);
        Assert.AreSame(bridge.transform, rope.endTransform);
        // What plain C# changes of one isn't the match's
        LogAssert.Expect(LogType.Warning, new Regex("Bridge's NavMeshLink was changed outside simulated code, so the match changed it back"));
        Turn(bridge.other, true);
        yield return Until(() => !Down(bridge.other), "it to be pulled up again");
        bridge.Pull();
        yield return Until(() => Down(bridge.link) && Down(bridge.other), "it to be let down");
        walker.Go();
        second.Go();
        yield return Until(() => There(walker) && There(second), "both to go over");
    }

    // Down a link its NavMesh was baked with, which nobody goes up
    [UnityTest]
    public IEnumerator OneGoesDownACliff()
    {
        yield return Plays();
        Guard faller = Named("Faller"), climber = Named("Climber");
        faller.Go();
        climber.Go();
        yield return Until(() => Agent(climber).pathStatus == Navigation.PathStatus.Partial, "it to find no way up");
        yield return Until(() => Agent(faller).isOnOffMeshLink, "it to go down");
        var data = Agent(faller).currentOffMeshLinkData;
        Assert.IsTrue(data.valid && data.activated);
        Assert.AreEqual(OffMeshLinkType.LinkTypeDropDown, data.linkType);
        Assert.IsTrue(data.owner == null);
        Assert.Greater(data.startPos.y - data.endPos.y, 2.5f, "from the top to the bottom");
        yield return Until(() => There(faller), "it to get there");
        yield return Until(() => !Agent(climber).hasPath, "it to stand");
        Assert.Less(climber.transform.position.y, 2.5f, "it's at the foot of the cliff");
    }

    // The one in code has the members and the defaults of Unity's
    [Test]
    public void TheLinkInCodeIsAsUnitys()
    {
        var on = new GameObject("Unity's");
        try
        {
            var unitys = on.AddComponent<NavMeshLink>();
            var ours = new Navigation.Link();
            void Same(string when)
            {
                Assert.AreEqual(unitys.enabled, ours.enabled, when);
#if UNITY_6000_0_OR_NEWER
                Assert.AreEqual(unitys.activated, ours.activated, when);
                Assert.AreEqual(unitys.startTransform, ours.startTransform, when);
                Assert.AreEqual(unitys.endTransform, ours.endTransform, when);
#endif
                Assert.AreEqual(unitys.startPoint, ours.startPoint, when);
                Assert.AreEqual(unitys.endPoint, ours.endPoint, when);
                Assert.AreEqual(unitys.width, ours.width, when);
                Assert.AreEqual(unitys.costModifier, ours.costModifier, when);
                Assert.AreEqual(unitys.bidirectional, ours.bidirectional, when);
                Assert.AreEqual(unitys.autoUpdate, ours.autoUpdate, when);
                Assert.AreEqual(unitys.area, ours.area, when);
            }
            Same("just made");
#if UNITY_6000_0_OR_NEWER
            unitys.activated = ours.activated = false;
            unitys.startTransform = ours.startTransform = on.transform;
            unitys.endTransform = ours.endTransform = on.transform;
#endif
            unitys.startPoint = ours.startPoint = Vector3.right;
            unitys.endPoint = ours.endPoint = Vector3.zero;
            unitys.width = ours.width = 2;
            unitys.costModifier = 0;
            ours.costModifier = 0;
            unitys.bidirectional = ours.bidirectional = false;
            unitys.autoUpdate = ours.autoUpdate = true;
            unitys.area = ours.area = 2;
            unitys.enabled = ours.enabled = false; // (last: Unity never forgets one that's made to follow its object while it's off)
            Same("all of them");
        }
        finally
        {
            Object.DestroyImmediate(on);
        }
    }
}
#endif
