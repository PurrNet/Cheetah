using System;
using System.Collections;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using File = System.IO.File;

// The guide's game between two machines, by a room's code as friends join: one editor opens the room and writes its code
// to GUIDE_ROOM, another reads it there and joins (unity/tests/guide.mjs)
public class OnlineTests
{
    static readonly string Room = Environment.GetEnvironmentVariable("GUIDE_ROOM");
    string held;

    void Press(ref PurrEmbedInput input)
    {
        if (held != null) input.Hold(held);
    }

#if UNITY_6000_5_OR_NEWER // (which has the search with no sort mode, and says the one with it is obsolete)
    static Player[] Players => UnityEngine.Object.FindObjectsByType<Player>();
#else
    static Player[] Players => UnityEngine.Object.FindObjectsByType<Player>(FindObjectsSortMode.None);
#endif

    static IEnumerator Until(Func<bool> met, float seconds, string what)
    {
        var until = Time.realtimeSinceStartup + seconds;
        while (!met())
        {
            var runner = PurrRunner.current;
            Assert.Less(Time.realtimeSinceStartup, until, $"waited for {what}. {Players.Length} players. {runner?.state} {runner?.message}");
            yield return null;
        }
    }

    IEnumerator Opened()
    {
        yield return SceneManager.LoadSceneAsync("Arena");
        var runner = UnityEngine.Object.FindAnyObjectByType<PurrRunner>();
        if (runner == null) runner = new GameObject("Purr").AddComponent<PurrRunner>();
        runner.editInput += Press;
        if (runner.state == PurrSessionState.Offline) runner.Request(PurrRequest.Start);
        Assert.IsTrue(runner.running, $"the match runs: {runner.message}");
    }

    [UnityTest, Timeout(400000)]
    public IEnumerator Host()
    {
        yield return Opened();
        Session.Open();
        // Its code, and not its address: a room on the relay
        yield return Until(() => !string.IsNullOrEmpty(PurrRunner.current.room) && !PurrRunner.current.room.Contains(":"), 60, "a room's code");
        File.WriteAllText(Room + ".new", PurrRunner.current.room);
        File.Move(Room + ".new", Room);
        yield return Until(() => Players.Length == 2, 200, "the friend to join");
        var friend = Players.Single(p => !p.isOwner);
        var from = friend.transform.position;
        yield return Until(() => friend.transform.position.x > from.x + 2, 60, "the friend to walk");
        yield return Until(() => friend.score > 0, 90, "the friend to score");
        Debug.Log($"[measured] the guide's game through {PurrRunner.current.room}: the friend walked and scored on the host's machine");
        yield return Until(() => Players.Length == 1, 60, "the friend to leave, and its player to go");
        File.Delete(Room);
    }

    [UnityTest, Timeout(400000)]
    public IEnumerator Friend()
    {
        yield return Until(() => File.Exists(Room), 200, "the host's code");
        yield return Opened();
        Session.Join(File.ReadAllText(Room));
        yield return Until(() => Players.Length == 2 && Players.Any(p => p.isOwner) && PurrRunner.current.state == PurrSessionState.Connected, 60, "both players");
        var me = Players.Single(p => p.isOwner);
        var host = Players.Single(p => !p.isOwner);
        Debug.Log($"[measured] joined through the relay: {PurrRunner.current.status.pingMs} ms");
        var from = me.transform.position.x;
        held = "d";
        yield return Until(() => me.transform.position.x > from + 3, 20, "D to walk");
        // To the host's player, then shots at it: three hits score
        yield return Walk(me, host.transform.position, 4);
        var until = Time.realtimeSinceStartup + 60;
        while (me.score == 0)
        {
            Assert.Less(Time.realtimeSinceStartup, until, $"three hits score: I'm at {me.transform.position}, the host at {host.transform.position} with {host.health}");
            held = "space";
            yield return new WaitForSecondsRealtime(0.1f);
            held = null;
            yield return new WaitForSecondsRealtime(0.2f);
        }
        yield return new WaitForSecondsRealtime(2);
        Session.Leave();
        yield return new WaitForSecondsRealtime(1);
    }

    // First beside it on the x axis, then in line with it on z, so it ends facing it along x
    IEnumerator Walk(Player me, Vector3 to, float apart)
    {
        yield return Along(() => to.z - me.transform.position.z, "w", "s");
        yield return Along(() => to.x - apart - me.transform.position.x, "d", "a");
        held = "d";
        yield return new WaitForSecondsRealtime(0.1f);
        held = null;
        yield return new WaitForSecondsRealtime(0.3f);
    }

    IEnumerator Along(Func<float> left, string up, string down)
    {
        var until = Time.realtimeSinceStartup + 20;
        while (Mathf.Abs(left()) > 0.2f)
        {
            Assert.Less(Time.realtimeSinceStartup, until, $"{left()} left to walk");
            held = left() > 0 ? up : down;
            yield return null;
        }
        held = null;
        yield return new WaitForSecondsRealtime(0.3f);
    }
}
