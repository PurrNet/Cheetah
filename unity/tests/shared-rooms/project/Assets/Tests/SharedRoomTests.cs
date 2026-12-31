// Edits in a Consensus room of two Unity editors, each on a copy of the project of its own:
// what either saves goes into the match on both, with what the other saved still in it, and neither's files change. So
// does a value either changes in its Inspector.
// Once in a room of PurrRunner's own and once in PurrTransport's. unity/tests/shared_rooms.mjs starts both editors, and
// the relay on this machine, which compares the hash of every tick's world.
#if UNITY_EDITOR
using System;
using System.Collections;
using System.IO;
using System.Reflection;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet;
using PurrNet.Cheetah.Unity;
using PurrNet.Transports;
using UnityEditor;
using UnityEngine;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;
using Session = PurrNet.Cheetah.Session;

public class SharedRoomTests
{
    const string Script = "Assets/Game/Counter.cs";
    static readonly string signals = Environment.GetEnvironmentVariable("SHARED_ROOMS_SIGNALS");
    static readonly bool one = Environment.GetEnvironmentVariable("SHARED_ROOMS_ROLE") == "one";
    static readonly string relayAt = Environment.GetEnvironmentVariable("PURR_RELAY");

    PurrRunner runner;
    NetworkManager manager;
    string flavor, original, built;

    static Counter World() => Object.FindAnyObjectByType<Counter>();

    void Signal(string name, string text = "")
    {
        var file = Path.Combine(signals, flavor + "-" + name);
        File.WriteAllText(file + ".part", text);
        File.Move(file + ".part", file);
    }

    // null: not yet. Windows can hold a file for a moment after it got its name, and the next frame reads it
    string Signalled(string name)
    {
        var file = Path.Combine(signals, flavor + "-" + name);
        try { return File.Exists(file) ? File.ReadAllText(file) : null; }
        catch (IOException) { return null; }
    }

    IEnumerator Until(Func<bool> done, string what, double seconds = 300)
    {
        var end = Time.realtimeSinceStartupAsDouble + seconds;
        while (!done())
        {
            if (File.Exists(Path.Combine(signals, "abort"))) Assert.Fail("the other editor failed while this one waited for " + what);
            if (Time.realtimeSinceStartupAsDouble > end)
                Assert.Fail($"waited {seconds} s for {what}: {runner?.state} '{runner?.message}', first {World()?.first}, second {World()?.second}, builds {runner?.buildsTaken}");
            yield return null;
        }
    }

    const BindingFlags Any = BindingFlags.Static | BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;
    static Type OfEditor(string name) => Type.GetType($"PurrNet.Cheetah.Editor.{name}, PurrNet.Cheetah.Editor", true);
    static bool Asked => (bool)OfEditor("PurrMatchEdits").GetProperty("Asking", Any).GetValue(null);
    static string Built => (string)OfEditor("PurrMatchEdits").GetMethod("Simulation", Any).Invoke(null,
        new[] { typeof(PurrRunner).Assembly.GetType("PurrNet.Cheetah.Unity.PurrLibrary", true).GetProperty("PlayFolder", Any).GetValue(null) });
    static bool Building => (bool)OfEditor("PurrBuild").GetProperty("Building", Any).GetValue(null);
    static void Accept() => OfEditor("PurrMatchEdits").GetMethod("Answer", Any).Invoke(null, new object[] { "yes" });

    static string Fixed => (string)OfEditor("PurrInspected").GetMethod("Fixed", Any).Invoke(null, new object[] { World() != null ? World().gameObject : null });

    // As Unity's Inspector changes a field
    static void Inspect(string field, int value)
    {
        var shown = new SerializedObject(World());
        shown.FindProperty(field).intValue = value;
        Assert.IsTrue(shown.ApplyModifiedProperties());
        Undo.FlushUndoRecordObjects();
    }

    void Save(string text)
    {
        File.WriteAllText(Script, text);
        AssetDatabase.ImportAsset(Script);
    }

    GameObject Shown()
    {
        var shape = new GameObject("Counter");
        shape.SetActive(false);
        shape.AddComponent<Counter>();
        return shape;
    }

    [UnityTest, Order(1), Timeout(1500000)]
    public IEnumerator EditsGoBothWaysInARoomOfTheRunnersOwn()
    {
        flavor = "runner";
        var holder = new GameObject("Purr");
        holder.SetActive(false);
        runner = holder.AddComponent<PurrRunner>();
        runner.hostingMode = PurrHostingMode.Consensus;
        runner.views.Add(new PurrViewRule { match = "Counter", prefab = Shown() });
        holder.SetActive(true);
        yield return Until(() => runner.running, "the game to start");
        if (one)
        {
            Session.Open();
            yield return Until(() => runner.room.Length > 0, "a room");
            Signal("room", runner.room);
        }
        else
        {
            string room = null;
            yield return Until(() => (room = Signalled("room")) != null, "the other's room");
            Session.Join(room);
        }
        yield return Play();
    }

    [UnityTest, Order(2), Timeout(1500000)]
    public IEnumerator EditsGoBothWaysInARoomOfPurrTransport()
    {
        flavor = "transport";
        var network = new GameObject("NetworkManager");
        network.SetActive(false);
        var relay = network.AddComponent<PurrTransport>();
        relay.masterServer = relayAt + "/consensus/";
        relay.roomName = "shared-rooms";
        relay.projectKey = Environment.GetEnvironmentVariable("PURR_CONSENSUS_TEST_PROJECT");
        if (one) relay.SetServer(new RelayServer { region = "local", host = "127.0.0.1" });
        manager = network.AddComponent<NetworkManager>();
        manager.tickRate = 60;
        manager.startServerFlags = manager.startClientFlags = StartFlags.None;
        manager.SetNetworkRules(ScriptableObject.CreateInstance<NetworkRules>());
        var prefabs = ScriptableObject.CreateInstance<NetworkPrefabs>();
        prefabs.autoGenerate = false;
        manager.SetPrefabProvider(prefabs);
        manager.transport = relay;
        network.SetActive(true);
        runner = new GameObject("Purr").AddComponent<PurrRunner>();
        runner.views.Add(new PurrViewRule { match = "Counter", prefab = Shown() });
        Assert.AreEqual("PurrConsensusNetwork", runner.network?.GetType().Name);
        if (one)
        {
            manager.StartHost();
            yield return Until(() => manager.isClient && World() != null, "the room to open");
            Signal("room");
        }
        else
        {
            yield return Until(() => Signalled("room") != null, "the other's room");
            manager.StartClient();
        }
        yield return Play();
    }

    IEnumerator Play()
    {
        original = File.ReadAllText(Script);
        built = Built;
        StringAssert.Contains("first = 1;", original);
        StringAssert.Contains("second = 1;", original);
        // In the room (2), and not still in the match of its own that it plays until then, as another player
        yield return Until(() => runner.status.consensus == 2 && runner.state == PurrSessionState.Connected && World() != null && World().first == 1,
            "this player to be in the match");
        Signal(one ? "one-in" : "two-in");
        yield return Until(() => Signalled(one ? "two-in" : "one-in") != null, "the other player to be in the match");
        var player = runner.status.player;

        // One's edit, which two is asked about and doesn't have in its project
        if (one) Save(original.Replace("first = 1;", "first = 2;"));
        else
        {
            yield return Until(() => Asked, "to be asked as the other player changes something");
            var before = runner.status.verifiedTick;
            yield return Until(() => runner.status.verifiedTick > before + 30, "the match to play on meanwhile");
            Assert.AreEqual(1, World().first, "nothing of theirs runs before yes");
            Accept();
        }
        yield return Until(() => World()?.first == 2, "one's edit");
        Assert.AreEqual(1, World().second);

        // Two's, of the project without one's: the match has both
        if (!one)
        {
            Assert.AreEqual(original, File.ReadAllText(Script), "the project's files are its own");
            Save(original.Replace("second = 1;", "second = 2;"));
        }
        else
        {
            yield return Until(() => Asked, "to be asked as the other player changes something");
            Accept();
        }
        yield return Until(() => World()?.second == 2, "two's edit");
        Assert.AreEqual(2, World().first, "one's edit is still in");
        Signal(one ? "one-both" : "two-both");
        yield return Until(() => Signalled(one ? "two-both" : "one-both") != null, "the other to have both");

        // One undoes its own, and two's stays
        if (one) Save(original);
        yield return Until(() => World()?.first == 1, "one's edit to be undone");
        Assert.AreEqual(2, World().second, "two's edit is still in");
        Signal(one ? "one-undone" : "two-undone");
        yield return Until(() => Signalled(one ? "two-undone" : "one-undone") != null, "the other to have it undone");

        // Both change one line: the last save counts, and who made it is told
        if (one)
        {
            LogAssert.Expect(LogType.Warning, new Regex("You and another player changed the same lines of Rooms.Game, and the match takes yours"));
            Save(original.Replace("second = 1;", "second = 3;"));
        }
        yield return Until(() => World()?.second == 3, "the last save of the line both changed");

        // A value each changes in its Inspector, one after the other
        yield return Until(() => Fixed == null, "both to be known to be editors");
        if (one) Inspect("ticks", 1000000);
        yield return Until(() => World()?.ticks >= 1000000, "the number one's Inspector was given");
        Signal(one ? "one-given" : "two-given");
        yield return Until(() => Signalled(one ? "two-given" : "one-given") != null, "the other to have it");
        if (!one) Inspect("ticks", 2000000);
        yield return Until(() => World()?.ticks >= 2000000, "the number two's Inspector was given");

        var tick = runner.status.verifiedTick;
        yield return Until(() => runner.status.verifiedTick > tick + 120, "ticks after the edits to verify");
        Assert.AreEqual(player, runner.status.player);
        Assert.AreEqual(0, runner.buildsStartedOver);
        Assert.AreEqual(0, runner.status.resyncs);
        Assert.AreEqual(4, runner.buildsTaken);
        Signal(one ? "one-done" : "two-done");
        yield return Until(() => Signalled(one ? "two-done" : "one-done") != null, "the other to be done");
    }

    [UnityTearDown]
    public IEnumerator TearDown()
    {
        if (original != null)
        {
            // Both projects are built as they were before the next room
            Save(original);
            var end = Time.realtimeSinceStartupAsDouble + 120;
            while ((Built != built || Building) && Time.realtimeSinceStartupAsDouble < end) yield return null;
        }
        original = null;
        if (TestContext.CurrentContext.Result.Outcome.Status == NUnit.Framework.Interfaces.TestStatus.Failed)
            File.WriteAllText(Path.Combine(signals, "abort"), "");
        if (manager != null) manager.StopClient();
        else if (runner != null) Session.Leave();
        yield return null;
        if (runner != null) Object.Destroy(runner.gameObject);
        if (manager != null) Object.Destroy(manager.gameObject);
        runner = null;
        manager = null;
        yield return null;
    }
}
#endif
