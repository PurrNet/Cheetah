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

// Shove, played through its own buttons and keys: alone, and by two editors through a room's code (GUIDE_ROOM)
public class ShoveTests
{
    static readonly string Room = Environment.GetEnvironmentVariable("GUIDE_ROOM");
    string[] held = { };
    PurrRunner runner;

    void Press(ref PurrEmbedInput input)
    {
        foreach (var key in held) input.Hold(key);
    }

    static Shover[] Players => All<Shover>();
    static Shover Me => Players.FirstOrDefault(p => p.isOwner);
    static Round Round => UnityEngine.Object.FindAnyObjectByType<Round>();
    static Hud Hud => UnityEngine.Object.FindAnyObjectByType<Hud>();

    // Unity's search in no order, by the call the editor has: from Unity 6000.5 on the one with a sort mode is obsolete
    static T[] All<T>() where T : UnityEngine.Object
    {
#if UNITY_6000_5_OR_NEWER
        return UnityEngine.Object.FindObjectsByType<T>();
#else
        return UnityEngine.Object.FindObjectsByType<T>(FindObjectsSortMode.None);
#endif
    }

    IEnumerator Until(Func<bool> met, float seconds, string what)
    {
        var until = Time.realtimeSinceStartup + seconds;
        while (!met())
        {
            if (Time.realtimeSinceStartup > until) Assert.Fail($"waited for {what}. {State()}");
            yield return null;
        }
    }

    string State() => $"{runner.state} {runner.message} {Round?.state} {Round?.secondsLeft} s left; " + string.Join(", ", Players.Select(p => $"{p.player} at {p.transform.position} with {p.coins}, fell {p.falls}"));

    IEnumerator Opened()
    {
        yield return SceneManager.LoadSceneAsync("Shove");
        runner = UnityEngine.Object.FindAnyObjectByType<PurrRunner>();
        if (runner == null) runner = new GameObject("Purr").AddComponent<PurrRunner>();
        runner.editInput += Press;
        if (runner.state == PurrSessionState.Offline) runner.Request(PurrRequest.Start);
        Assert.IsTrue(runner.running, $"the match runs: {runner.message}");
        yield return Until(() => Me != null, 20, "my player");
    }

    IEnumerator Closed()
    {
        held = new string[0];
        UnityEngine.Object.Destroy(runner.gameObject);
        yield return null;
    }

    // Keys toward a place on the platform
    void Toward(Vector3 to)
    {
        var way = to - Me.transform.position;
        var keys = new System.Collections.Generic.List<string>();
        if (Mathf.Abs(way.x) > 0.2f) keys.Add(way.x > 0 ? "d" : "a");
        if (Mathf.Abs(way.z) > 0.2f) keys.Add(way.z > 0 ? "w" : "s");
        held = keys.ToArray();
    }

    // ...or a step round the hunter where it stands in the way, on the side of the platform's middle: it weighs as much as a
    // player and never slows down, so one who keeps walking into it is pushed off the platform for the rest of the round
    static Vector3 PastTheHunter(Vector3 to)
    {
        var me = Me.transform.position;
        var hunter = UnityEngine.Object.FindAnyObjectByType<Hunter>().transform.position - me;
        hunter.y = 0;
        if (hunter.magnitude > 2.5f || Vector3.Dot(hunter, to - me) <= 0) return to;
        var side = Vector3.Cross(Vector3.up, hunter).normalized;
        return me + (Vector3.Dot(side, me) > 0 ? -side : side) * 3;
    }

    [UnityTest, Timeout(200000)]
    public IEnumerator ARoundIsPlayedAloneTwice()
    {
        yield return Opened();
        for (int round = 1; round <= 2; round++)
        {
            Hud.ready.onClick.Invoke();
            yield return Until(() => Round.state == RoundState.Playing, 10, "the round to start");
            Assert.AreEqual(round, Round.rounds);
            var most = 0;
            while (Round.state == RoundState.Playing)
            {
                var coin = All<Coin>().OrderBy(c => (c.transform.position - Me.transform.position).sqrMagnitude).FirstOrDefault();
                if (coin != null) Toward(PastTheHunter(coin.transform.position));
                most = Mathf.Max(most, Me.coins);
                yield return null;
            }
            held = new string[0];
            Assert.Greater(most, 2, $"coins were taken. {State()}");
            Assert.AreEqual(RoundState.Over, Round.state);
            yield return Until(() => Hud.line.text.Contains("won with"), 5, "the winner on the screen");
            Assert.AreEqual(0, All<Coin>().Length, "the round's coins are gone");
        }
        Debug.Log($"[measured] Shove alone: {Hud.line.text}, the hunter hit {UnityEngine.Object.FindAnyObjectByType<Hunter>().hits} times");
        yield return Closed();
    }

    [UnityTest, Timeout(60000)]
    public IEnumerator WalkingOffThePlatformBringsThePlayerBack()
    {
        yield return Opened();
        held = new[] { "a" };
        yield return Until(() => Me.falls == 1, 20, "the player to fall");
        held = new string[0];
        yield return Until(() => Me.transform.position.y > 0.5f, 5, "the player to be back");
        yield return Closed();
    }

    [UnityTest, Timeout(400000)]
    public IEnumerator Host()
    {
        yield return Opened();
        Hud.host.onClick.Invoke();
        yield return Until(() => !string.IsNullOrEmpty(runner.room) && !runner.room.Contains(":"), 60, "a room's code");
        File.WriteAllText(Room + ".new", runner.room);
        File.Move(Room + ".new", Room);
        yield return Until(() => Players.Length == 2, 200, "the friend to join");
        Hud.ready.onClick.Invoke();
        yield return Until(() => Round.state == RoundState.Playing, 30, "both to be ready");
        // Stands still to be shoved
        var from = Me.transform.position;
        yield return Until(() => Round.state == RoundState.Over, 60, "the round to end");
        Debug.Log($"[measured] Shove online, the host's machine: {Hud.line.text}; {State()}");
        Assert.IsTrue(Me.falls > 0 || (Me.transform.position - from).magnitude > 0.5f, $"the friend shoved the host. {State()}");
        File.WriteAllText(Room + ".won", Hud.line.text);
        yield return Until(() => Players.Length == 1, 60, "the friend to leave");
        yield return Closed();
    }

    [UnityTest, Timeout(400000)]
    public IEnumerator Friend()
    {
        yield return Until0(() => File.Exists(Room), 200);
        yield return Opened();
        Hud.code.text = File.ReadAllText(Room);
        Hud.join.onClick.Invoke();
        yield return Until(() => Players.Length == 2 && Me != null && Round != null && Hud != null && runner.state == PurrSessionState.Connected, 60, "both players");
        Hud.ready.onClick.Invoke();
        yield return Until(() => Round.state == RoundState.Playing, 30, "both to be ready");
        while (Round.state == RoundState.Playing)
        {
            var host = Players.FirstOrDefault(p => !p.isOwner);
            if (host != null && Me != null)
            {
                Toward(host.transform.position);
                if ((host.transform.position - Me.transform.position).magnitude < 3 && Time.frameCount % 2 == 0) held = held.Append("space").ToArray();
            }
            yield return null;
        }
        held = new string[0];
        yield return Until0(() => File.Exists(Room + ".won"), 30);
        yield return new WaitForSecondsRealtime(0.5f);
        Assert.AreEqual(File.ReadAllText(Room + ".won"), Hud.line.text, "both machines show the same winner");
        Session.Leave();
        yield return new WaitForSecondsRealtime(1);
        yield return Closed();
    }

    static IEnumerator Until0(Func<bool> met, float seconds)
    {
        var until = Time.realtimeSinceStartup + seconds;
        while (!met() && Time.realtimeSinceStartup < until) yield return null;
        Assert.IsTrue(met(), "the host's file");
    }
}
