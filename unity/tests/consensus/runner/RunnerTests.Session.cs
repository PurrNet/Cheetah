// Session in a menu's plain C#: calls that are awaited, its events and its players, and a menu that gives way to the
// level once it's known how the call went.
using System;
using System.Collections;
using System.Collections.Generic;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using DisconnectReason = PurrNet.Cheetah.DisconnectReason;
using Object = UnityEngine.Object;
using PlayerID = PurrNet.PlayerID;
using Session = PurrNet.Cheetah.Session;
using SessionResult = PurrNet.Cheetah.SessionResult;

public partial class RunnerTests
{
    // What a lobby's handlers heard, in order
    sealed class Lobbied : IDisposable
    {
        public readonly List<string> said = new List<string>();

        public Lobbied()
        {
            Session.Connected += Connected;
            Session.Disconnected += Disconnected;
            Session.RoomChanged += RoomChanged;
            Session.PlayerJoined += Joined;
            Session.PlayerLeft += Left;
            Session.HostChanged += HostChanged;
        }

        public void Dispose()
        {
            Session.Connected -= Connected;
            Session.Disconnected -= Disconnected;
            Session.RoomChanged -= RoomChanged;
            Session.PlayerJoined -= Joined;
            Session.PlayerLeft -= Left;
            Session.HostChanged -= HostChanged;
        }

        void Connected() => said.Add("connected " + Session.players.Count);
        void Disconnected(DisconnectReason reason, string message) => said.Add("gone " + reason);
        void RoomChanged(string room) => said.Add("room " + room);
        void Joined(PlayerID player) => said.Add("joined");
        void Left(PlayerID player) => said.Add("left");
        void HostChanged(bool here) => said.Add("host " + here);

        public string All => string.Join("; ", said);
    }

    IEnumerator Done(Task<SessionResult> asked, string what)
    {
        yield return Until(() => asked.IsCompleted, what);
        Assert.IsNull(asked.Exception, what);
    }

    [UnityTest]
    public IEnumerator AnAwaitedOpenHasTheRoomsCode()
    {
        using var lobby = new Lobbied();
        Begin(PurrHostingMode.ProjectDefault, Key, alone: true);
        yield return Until(() => LobbyView.ticks >= 30, "alone");
        Assert.AreEqual("connected 1", lobby.All);
        Assert.AreEqual(1, Session.players.Count);

        // As a button's handler: what follows the await runs once the room is there
        string shown = null;
        async void Press()
        {
            var result = await Session.OpenAsync();
            shown = result.ok ? result.room : result.message;
        }
        Press();
        Assert.IsNull(shown);
        yield return Until(() => shown != null, "opened");
        Assert.AreEqual(6, shown.Length, shown);
        Assert.AreEqual(runner.room, shown);
        yield return Until(() => InRoom(runner), "in the room");
        Assert.AreEqual($"connected 1; connected 1; room {shown}", lobby.All);

        Session.Leave();
        yield return Until(() => lobby.said.Count == 5, "left");
        Assert.AreEqual($"connected 1; connected 1; room {shown}; gone Left; room ", lobby.All);
        Assert.AreEqual(0, Session.players.Count);
    }

    [UnityTest]
    public IEnumerator ARoomHasTheCodeItsGameGaveIt()
    {
        Begin(PurrHostingMode.ProjectDefault, Key, alone: true);
        yield return Until(() => LobbyView.ticks >= 30, "alone");
        LogAssert.ignoreFailingMessages = true; // The runner logs what is no code too
        var wrong = Session.OpenAsync(code: "FRIDAY");
        yield return Done(wrong, "no code");
        Assert.IsFalse(wrong.Result.ok);
        StringAssert.Contains("Session.Open: \"FRIDAY\" can't be a room's code. A code has 6 characters", wrong.Result.message);
        LogAssert.ignoreFailingMessages = false;

        Session.Open(code: "frxday");
        yield return Until(() => InRoom(runner), "in the room");
        Assert.AreEqual("FRXDAY", runner.room);
    }

    [UnityTest]
    public IEnumerator AnAwaitedJoinThatFailsSaysWhy()
    {
        using var lobby = new Lobbied();
        Begin(PurrHostingMode.ProjectDefault, Key, alone: true);
        yield return Until(() => LobbyView.ticks >= 30, "alone");
        var empty = Session.JoinAsync("  ");
        Assert.IsTrue(empty.IsCompleted && !empty.Result.ok);
        Assert.AreEqual("Enter the match's code.", empty.Result.message);

        LogAssert.ignoreFailingMessages = true; // The runner logs it too
        var asked = Session.JoinAsync("ZZZZZZ");
        yield return Done(asked, "joining");
        Assert.IsFalse(asked.Result.ok);
        Assert.AreEqual("", asked.Result.room);
        Assert.AreEqual(runner.message, asked.Result.message);
        Assert.IsNotEmpty(asked.Result.message);
        Assert.AreEqual((DisconnectReason)runner.status.reason, asked.Result.reason);
        Debug.Log("[said] " + asked.Result.reason + ": " + asked.Result.message);
        Assert.AreEqual("connected 1; gone " + asked.Result.reason, lobby.All);
    }

    [UnityTest]
    public IEnumerator ACallThatTakesAnothersPlaceEndsIt()
    {
        Begin(PurrHostingMode.ProjectDefault, Key, alone: true);
        yield return Until(() => LobbyView.ticks >= 30, "alone");
        var opened = Session.OpenAsync();
        yield return null;
        var again = Session.OpenAsync(); // A button pressed twice: both open the one match
        yield return Done(opened, "opening");
        yield return Done(again, "opening again");
        Assert.IsTrue(opened.Result.ok, opened.Result.message);
        Assert.IsTrue(again.Result.ok, again.Result.message);
        Assert.AreEqual(opened.Result.room, again.Result.room);

        LogAssert.ignoreFailingMessages = true; // The runner logs them too
        var first = Session.JoinAsync("ZZZZZZ");
        yield return null;
        yield return null;
        var second = Session.JoinAsync("YYYYYY");
        yield return Done(first, "the first");
        Assert.IsFalse(first.Result.ok);
        Assert.AreEqual(DisconnectReason.Left, first.Result.reason);
        Assert.AreEqual("Another call took its place.", first.Result.message);
        Assert.IsFalse(second.IsCompleted);
        var refused = Session.OpenAsync(); // Of a match this machine may be about to be in
        yield return Done(refused, "opening while it joins");
        Assert.IsFalse(refused.Result.ok);
        StringAssert.Contains("in a match already", refused.Result.message);
        yield return Done(second, "the second");
        Assert.IsFalse(second.Result.ok);
        Assert.AreNotEqual(first.Result.message, second.Result.message);

        // And one whose game ends under it
        var last = Session.JoinAsync("ZZZZZZ");
        Object.Destroy(holder);
        yield return Done(last, "the last");
        Assert.AreEqual("This machine's game ended first.", last.Result.message);
    }

    static string Loaded()
    {
        var names = new List<string>();
        for (var i = 0; i < SceneManager.sceneCount; i++) names.Add(SceneManager.GetSceneAt(i).name);
        return string.Join(", ", names);
    }

    // The menu stays up till the result is known, and the level takes its place then
    [UnityTest]
    public IEnumerator AMenuJoinsWithTheLevelsName([Values(false, true)] bool first)
    {
        yield return SceneManager.LoadSceneAsync("Menu");
        MakesRunners(true);
        LogAssert.Expect(LogType.Warning, Unlinked);
        var opened = Session.OpenAsync(scene: "Race");
        runner = PurrRunner.current;
        yield return Done(opened, "opening");
        Assert.IsTrue(opened.Result.ok, opened.Result.message);
        Assert.AreEqual("Menu", Loaded(), "as the result is known");
        yield return OnlyInTheRoom("Race");
        yield return Until(() => Loaded() == "Race", "the menu gone");
        Assert.AreEqual("Race", SceneManager.GetActiveScene().name);
        Assert.AreEqual(runner.room, opened.Result.room);
        yield return Until(() => runner.status.verifiedTick > 30, "playing"); // So the next to join is a late one

        Session.Leave();
        yield return SceneManager.LoadSceneAsync("Menu");
        yield return Until(() => runner.state == PurrSessionState.Offline, "left");
        if (first)
        {
            Object.Destroy(runner.gameObject);
            yield return null;
            yield return null;
            runner = null;
        }
        using var lobby = new Lobbied();
        var joined = Session.JoinAsync(opened.Result.room, scene: "Race");
        if (first) runner = PurrRunner.current;
        yield return Done(joined, "joining");
        Assert.IsTrue(joined.Result.ok, joined.Result.message);
        Assert.AreEqual("Menu", Loaded(), "as the result is known");
        Assert.AreEqual(opened.Result.room, joined.Result.room);
        yield return OnlyInTheRoom("Race");
        yield return Until(() => Loaded() == "Race", "the menu gone");
        Assert.AreEqual(1, Session.players.Count);
        Assert.AreEqual($"connected 1; room {opened.Result.room}", lobby.All);
    }

    [UnityTest]
    public IEnumerator AMenuWhoseCallFailsStays([Values(false, true)] bool first)
    {
        LogAssert.ignoreFailingMessages = true;
        if (!first) // A match was played before
        {
            yield return SceneManager.LoadSceneAsync("First");
            Begin(PurrHostingMode.ProjectDefault, Key, alone: true);
            Object.DontDestroyOnLoad(holder);
            yield return Until(() => Playing() == "First", "alone");
            Session.Leave();
        }
        yield return SceneManager.LoadSceneAsync("Menu");
        if (!first) yield return Until(() => runner.state == PurrSessionState.Offline, "left");
        MakesRunners(true);
        for (var again = 0; again < 2; again++)
        {
            var asked = Session.JoinAsync("ZZZZZZ", scene: "Race");
            yield return Done(asked, "joining");
            Assert.IsFalse(asked.Result.ok);
            Assert.IsNotEmpty(asked.Result.message);
            var ends = Time.realtimeSinceStartupAsDouble + 1;
            while (Time.realtimeSinceStartupAsDouble < ends)
            {
                Assert.AreEqual("Menu", Loaded());
                yield return null;
            }
            if (first) Assert.IsTrue(PurrRunner.current == null, "The runner made for the call goes with it");
            else Assert.AreEqual(PurrSessionState.Offline, runner.state);
        }

        // The menu is as it was: the next call works
        var opened = Session.OpenAsync(scene: "Race");
        runner = PurrRunner.current;
        yield return Done(opened, "opening");
        Assert.IsTrue(opened.Result.ok, opened.Result.message);
        yield return OnlyInTheRoom("Race");
        yield return Until(() => Loaded() == "Race", "the menu gone");
    }

    [UnityTest]
    public IEnumerator AMenuIsToldOfASceneThatCantBePlayed()
    {
        yield return SceneManager.LoadSceneAsync("Menu");
        MakesRunners(true);
        var thrown = Assert.Throws<ArgumentException>(() => Session.JoinAsync("ZZZZZZ", scene: "Nowhere"));
        StringAssert.Contains("no scene of the build is named \"Nowhere\"", thrown.Message);
        LogAssert.ignoreFailingMessages = true;
        var asked = Session.OpenAsync(scene: "Menu");
        yield return Done(asked, "opening");
        Assert.IsFalse(asked.Result.ok);
        StringAssert.Contains("Menu has no simulated objects", asked.Result.message);
        Assert.AreEqual("Menu", Loaded());
    }

    [UnityTest]
    public IEnumerator AnAwaitedJoinWithNoLevelSaysToNameIt()
    {
        yield return SceneManager.LoadSceneAsync("Menu");
        var asked = Session.JoinAsync("ZZZZZZ");
        var from = Time.realtimeSinceStartupAsDouble;
        yield return Done(asked, "joining");
        Assert.Greater(Time.realtimeSinceStartupAsDouble - from, 4);
        Assert.IsFalse(asked.Result.ok);
        StringAssert.Contains("scene: \"Race\"", asked.Result.message);

        // The level loaded by hand is the older way, and it's awaited as well
        MakesRunners(true);
        LogAssert.Expect(LogType.Warning, Unlinked);
        var opened = Session.OpenAsync();
        SceneManager.LoadScene("Race");
        yield return Done(opened, "opening");
        Assert.IsTrue(opened.Result.ok, opened.Result.message);
        yield return OnlyInTheRoom("Race");
    }
}
