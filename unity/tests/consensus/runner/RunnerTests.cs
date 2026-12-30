// A PurrRunner's own Consensus rooms in Play, with no PurrNet network, on the relay
// runner.mjs runs on this machine.
using System;
using System.Collections;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;
using Session = PurrNet.Cheetah.Session;

public partial class RunnerTests
{
    GameObject holder;
    PurrRunner runner;

    IEnumerator Until(Func<bool> done, string what)
    {
        var ends = Time.realtimeSinceStartupAsDouble + 20;
        while (!done())
        {
            Assert.Less(Time.realtimeSinceStartupAsDouble, ends, runner == null ? $"{what}: no runner" : $"{what}: consensus={runner.status.consensus} state={runner.state} open={runner.status.open} reason={runner.status.reason} room={runner.room} ticks={LobbyView.ticks} players={LobbyView.players} scenes={Playing()} message={runner.message}");
            yield return null;
        }
    }

    // `alone`: a match of its own is started, for the room to be opened from
    void Begin(PurrHostingMode mode, string key, bool hosts = false, bool alone = false)
    {
        LobbyView.Set(0, 0);
        LobbyView.In(null, null);
        holder = new GameObject("Purr");
        holder.SetActive(false);
        runner = holder.AddComponent<PurrRunner>();
        runner.hostingMode = mode;
        runner.projectKey = key;
        if (hosts) runner.startServerFlags = PurrRunner.DefaultServerFlags; // As a runner added in the editor
        RunnerPlayer.Show(runner);
        holder.SetActive(true);
        if (alone) Session.Start();
    }

    static string Key => Environment.GetEnvironmentVariable("PURR_CONSENSUS_TEST_PROJECT");

    // The tests make their own runner, not the one a scene with simulated objects gets as it loads
    static void MakesRunners(bool on) => Set("LaterRunners", on);

    static void Set(string field, bool to) =>
        typeof(PurrRunner).GetField(field, System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic).SetValue(null, to);

    [SetUp]
    public void Own()
    {
        MakesRunners(false);
        Set("testRelaySaid", false); // Said once a run, and each test is one
    }

    [UnityTearDown]
    public IEnumerator End()
    {
        if (holder == null && runner != null) holder = runner.gameObject; // One a level brought
        runner = null;
        if (holder != null) Object.Destroy(holder);
        yield return null;
        yield return null;
    }

    [UnityTest]
    public IEnumerator OpensARoomWithABuildItRegisters()
    {
        Begin(PurrHostingMode.ProjectDefault, Key, alone: true); // The project's Consensus
        yield return Until(() => LobbyView.ticks >= 60, "alone");
        Assert.AreEqual(0, runner.status.consensus);
        Assert.AreEqual("", LobbyView.room);
        Assert.AreEqual("", LobbyView.region);
        Assert.AreEqual("", runner.roomRegion);
        Session.Open();
        yield return Until(() => runner.status.consensus == 1, "opening");
        Assert.AreEqual(1, runner.status.server, "The match goes on while its room opens");
        yield return Until(() => runner.status.consensus == 2 && runner.state == PurrSessionState.Connected && LobbyView.players == 1, "in the room");
        Assert.AreEqual(0, runner.status.server, "No machine runs a Consensus match");
        Assert.AreEqual(6, runner.room.Length);
        Assert.AreEqual(runner.room, LobbyView.room);
        Assert.AreEqual("local", LobbyView.region);
        Assert.AreEqual("local", runner.roomRegion);
        var code = runner.room;

        LogAssert.Expect(LogType.Warning, new Regex(@"Session\.End: no machine runs a Consensus room's match.*Match\.Finish\(\)"));
        Session.End();
        Session.Leave();
        yield return Until(() => runner.status.consensus == 0, "left");
        Assert.AreNotEqual(code, runner.room);
        Assert.AreEqual("", runner.roomRegion);
        Session.Start();
        yield return Until(() => LobbyView.region == "", "a match of its own, in no region");
    }

    [UnityTest]
    public IEnumerator WithNoProjectTheEditorHasRooms()
    {
        Begin(PurrHostingMode.ProjectDefault, "", alone: true);
        yield return Until(() => LobbyView.ticks >= 30, "alone");
        LogAssert.Expect(LogType.Warning, new Regex(@"this Consensus room has no PurrNet project, which works only in the editor and in a web build published to a temporary link\."));
        Session.Open();
        yield return Until(() => runner.status.consensus == 2 && runner.state == PurrSessionState.Connected && LobbyView.players == 1, "in the room");
        Assert.AreEqual(6, runner.room.Length);
        yield return null; // The warning is said in the frame after
    }

    // The scenes whose Placed the match runs, as "First" or "First, Race"
    internal static string Playing()
    {
        var names = new System.Collections.Generic.SortedSet<string>();
#if UNITY_6000_5_OR_NEWER // (which has the search with no sort mode, and says the one with it is obsolete)
        foreach (var one in Object.FindObjectsByType<Placed>())
#else
        foreach (var one in Object.FindObjectsByType<Placed>(FindObjectsSortMode.None))
#endif
            if (one.ticks > 0) names.Add(one.gameObject.scene.name);
        return string.Join(", ", names);
    }

    static bool InRoom(PurrRunner runner) => runner.status.consensus == 2 && runner.state == PurrSessionState.Connected && LobbyView.players == 1 && LobbyView.ticks > 30;

    [UnityTest]
    public IEnumerator ARoomStartsInTheSceneItWasOpenedFrom()
    {
        yield return SceneManager.LoadSceneAsync("Race");
        Begin(PurrHostingMode.ProjectDefault, Key, alone: true);
        yield return Until(() => LobbyView.ticks >= 60, "alone");
        Assert.AreEqual("Race", Playing(), "alone");
        var plain = new GameObject("Plain"); // In Race, which stays as it is
        Session.Open();
        yield return Until(() => InRoom(runner), "in the room");
        Assert.AreEqual("Race", Playing(), "in the room");
        Assert.IsTrue(plain != null, "the room loaded the scene again");
        Assert.AreEqual(1, SceneManager.sceneCount);
    }

    // In the room's match, having been in none of this machine's own on the way
    IEnumerator OnlyInTheRoom(string scene)
    {
        yield return Until(() =>
        {
            runner ??= PurrRunner.current;
            if (runner == null) return false;
            Assert.AreEqual(0, runner.status.server, "A match ran before the room's");
            return runner.status.consensus == 2 && runner.state == PurrSessionState.Connected && Playing().Length > 0;
        }, "in the room");
        Assert.AreEqual(scene, Playing());
    }

    [UnityTest]
    public IEnumerator AMatchOpenedAsItStartsIsTheRoomsAlone()
    {
        yield return SceneManager.LoadSceneAsync("Race");
        Begin(PurrHostingMode.ProjectDefault, Key);
        Session.Open();
        yield return OnlyInTheRoom("Race");
    }

    static readonly Regex Unlinked = new Regex(@"this Consensus room has no PurrNet project");

    [UnityTest]
    public IEnumerator AMenuOpensALevelInOneCall([Values(false, true)] bool async)
    {
        yield return SceneManager.LoadSceneAsync("Menu");
        MakesRunners(true);
        LogAssert.Expect(LogType.Warning, Unlinked); // The runner the level brings has no project's key here
        Session.Open();
        if (async) SceneManager.LoadSceneAsync("Race");
        else SceneManager.LoadScene("Race");
        yield return OnlyInTheRoom("Race");
        yield return null;
    }

    [UnityTest]
    public IEnumerator TheNextLevelAMenuOpensIsTheRoomsToo()
    {
        yield return SceneManager.LoadSceneAsync("First");
        Begin(PurrHostingMode.ProjectDefault, Key, alone: true);
        Object.DontDestroyOnLoad(holder);
        yield return Until(() => Playing() == "First", "alone");
        Session.Leave();
        yield return SceneManager.LoadSceneAsync("Menu");
        yield return Until(() => runner.state == PurrSessionState.Offline, "left");
        Session.Open();
        SceneManager.LoadSceneAsync("Race");
        yield return OnlyInTheRoom("Race");
    }

    // As the first thing a menu does, or after a match; the level it loads need not be the one the room plays
    [UnityTest]
    public IEnumerator AMenuJoinsARoomWithALevel([Values(false, true)] bool first, [Values("Race", "First")] string level)
    {
        yield return SceneManager.LoadSceneAsync("Menu");
        MakesRunners(true);
        LogAssert.Expect(LogType.Warning, Unlinked);
        Session.Open();
        SceneManager.LoadScene("Race");
        yield return OnlyInTheRoom("Race");
        yield return Until(() => runner.status.verifiedTick > 30, "playing"); // So the next to join is a late one
        var code = runner.room;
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
        Session.Join(code);
        SceneManager.LoadScene(level);
        yield return OnlyInTheRoom("Race");
        Assert.AreEqual(code, runner.room);
        yield return Until(() => SceneManager.sceneCount == 1, "in one scene");
    }

    [UnityTest]
    public IEnumerator AnOpenWithNoLevelSaysWhatItWaitsFor()
    {
        yield return SceneManager.LoadSceneAsync("Menu");
        Session.Open();
        LogAssert.Expect(LogType.Warning, new Regex(@"Session\.Open\(\) is waiting for a level.*SceneManager\.LoadScene"));
        var ends = Time.realtimeSinceStartupAsDouble + 7;
        while (Time.realtimeSinceStartupAsDouble < ends) yield return null;
        Session.Leave(); // Taken back
        MakesRunners(true);
        yield return SceneManager.LoadSceneAsync("Race");
        runner = PurrRunner.current;
        for (var i = 0; i < 30; i++) yield return null;
        Assert.AreEqual(PurrSessionState.Offline, runner.state, "a level loaded starts no match by itself");
        Session.Start();
        yield return Until(() => Playing() == "Race", "alone");
        Assert.AreEqual(0, runner.status.consensus);
    }

    [UnityTest]
    public IEnumerator APlayerHostedMatchIsStartedAndOpened()
    {
        yield return SceneManager.LoadSceneAsync("Race");
        Begin(PurrHostingMode.PlayerHosted, Key, alone: true);
        yield return Until(() => LobbyView.ticks >= 10, "alone");
        Session.Leave();
        yield return Until(() => runner.state == PurrSessionState.Offline, "left");
        Session.Open(47812);
        yield return Until(() => runner.status.open != 0 && runner.status.server != 0 && Playing() == "Race", "open");
    }

    [UnityTest]
    public IEnumerator StartFlagsWaitForTheRoom()
    {
        Begin(PurrHostingMode.ProjectDefault, Key, true);
        yield return Until(() =>
        {
            Assert.AreEqual(0, runner.status.server, "A match ran before the room's");
            return runner.status.consensus == 2 && runner.state == PurrSessionState.Connected && LobbyView.players == 1;
        }, "in the room");
        Assert.AreEqual(6, runner.room.Length);
    }

    [UnityTest]
    public IEnumerator StartFlagsPlayAloneWhereTheRoomIsRefused()
    {
        LogAssert.Expect(LogType.Error, new Regex("couldn't open the match to other players.*project", RegexOptions.IgnoreCase));
        Begin(PurrHostingMode.Consensus, "pk_pub_" + new string('a', 64), true);
        yield return Until(() => LobbyView.ticks >= 30, "alone");
        Assert.AreEqual(1, runner.status.server);
        Assert.AreEqual((uint)PurrDisconnect.Denied, runner.status.reason);
    }

    [UnityTest]
    public IEnumerator ARefusedRoomKeepsTheMatch()
    {
        Begin(PurrHostingMode.Consensus, "pk_pub_" + new string('a', 64), alone: true); // Nobody's
        yield return Until(() => LobbyView.ticks >= 30, "alone");
        LogAssert.Expect(LogType.Error, new Regex("couldn't open the match to other players.*project", RegexOptions.IgnoreCase));
        Session.Open();
        yield return Until(() => runner.status.reason == (uint)PurrDisconnect.Denied, "refused");
        Assert.AreEqual(0, runner.status.consensus);
        Assert.AreEqual(1, runner.status.server);
        var at = LobbyView.ticks;
        yield return Until(() => LobbyView.ticks > at + 30, "the match goes on");
    }

    [UnityTest]
    public IEnumerator APortIsPlayerHosted()
    {
        Begin(PurrHostingMode.Consensus, Key, alone: true);
        yield return Until(() => LobbyView.ticks >= 10, "alone");
        var at = LobbyView.ticks;
        Session.Open(47811);
        yield return Until(() => runner.status.open != 0, "open");
        Assert.AreEqual(0, runner.status.consensus);
        Assert.GreaterOrEqual(LobbyView.ticks, at, "The match stays the one it was");
    }
}
