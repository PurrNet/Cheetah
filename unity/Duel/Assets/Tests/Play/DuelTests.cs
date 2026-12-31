using System;
using System.Collections;
using System.Collections.Generic;
using NUnit.Framework;
using PurrNet;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Authoring.Duel;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Data = PurrNet.Cheetah.Game.Duel;
using Object = UnityEngine.Object;

// What C# hears of a .purr file's events and calls of its commands, through its component on a GameObject
public class DuelTests
{
    Player red, blue;
    Hud hud;

    static IEnumerator Until(Func<bool> so, string what)
    {
        for (var until = Time.realtimeSinceStartup + 20; !so();)
        {
            if (Time.realtimeSinceStartup > until) Assert.Fail("waited for " + what + ": " + PurrRunner.current?.message);
            yield return null;
        }
    }

    static IEnumerator Frames(int count)
    {
        for (var i = 0; i < count; i++) yield return null;
    }

    static bool Shown(Component item) => item.TryGetComponent<PurrEntity>(out var view) && view.showing;

    [UnitySetUp]
    public IEnumerator Open()
    {
        if (PurrRunner.current != null) Object.DestroyImmediate(PurrRunner.current.gameObject);
        yield return SceneManager.LoadSceneAsync("Duel", LoadSceneMode.Single);
        red = GameObject.Find("Red").GetComponent<Player>();
        blue = GameObject.Find("Blue").GetComponent<Player>();
        hud = Object.FindAnyObjectByType<Hud>();
        yield return Until(() => Shown(red) && Shown(blue), "the match to show the scene's fighters");
    }

    [UnityTearDown]
    public IEnumerator Close()
    {
        if (PurrRunner.current != null) Object.Destroy(PurrRunner.current.gameObject);
        yield return null;
    }

    [UnityTest]
    public IEnumerator AComponentsCommandReachesItsOwnEntity()
    {
        hud.Potion();
        yield return Until(() => red.health == 120, "Red to be healed");
        Assert.AreEqual(30, blue.health);
        red.Heal(500); // Which the match turns down
        blue.Heal(1);
        yield return Until(() => blue.health == 31, "Blue to be healed");
        Assert.AreEqual(120, red.health);
    }

    [UnityTest]
    public IEnumerator ACommandNamedAsAMessageOfUnitysIsCalledTheSame()
    {
        Assert.AreEqual(100, red.health, "Unity ran it itself");
        red.Reset(7);
        yield return Until(() => red.health == 7, "Red's health to be set");
        red.Reset();
        yield return Until(() => red.health == 100, "...and to its default");
    }

    [UnityTest]
    public IEnumerator EachKindOfValueArrives()
    {
        PlayerID me = default;
        red.Subscribe<Hit>(hit => me = hit.by);
        red.Strike(0, null);
        yield return Until(() => me != default, "who this machine plays as");
        red.Mark(new List<int> { 1, 2 }, new Badge { stars = 4, at = new Vector3(5, 0, 0), of = red.gameObject }, 6, new Vector3(0, 7, 0), me);
        yield return Until(() => red.marks != 0, "Red to be marked");
        Assert.AreEqual(363115, red.marks);
        yield return Until(() => red.reach == 6 + 5 + 700.5f, "Red's reach, which is shown on its way there");
        blue.Mark(null, new Badge(), null, null, default, 9, PurrNet.Cheetah.Game.Duel.Side.Red, "Blue", Vector3.zero);
        yield return Until(() => blue.marks != 0, "Blue to be marked");
        Assert.AreEqual((9000, 0f), (blue.marks, blue.reach));
    }

    [UnityTest]
    public IEnumerator AnEventIsHeardByTheOneItWasSentTo()
    {
        var all = new List<Hit>();
        var structs = new List<Data.Hit>();
        void Every(Hit hit) => all.Add(hit);
        void Value(Data.Hit hit) => structs.Add(hit);
        PurrEvents.Subscribe<Hit>(Every);
        PurrEvents.Subscribe<Data.Hit>(Value);
        red.Strike(9, blue.gameObject);
        yield return Until(() => hud.flashes == 1, "the HUD to hear Red hit");
        Assert.AreEqual(9, hud.damage);
        blue.Strike(4, null);
        yield return Until(() => all.Count == 2, "every hit to be heard");
        Assert.AreEqual((9, 4), (all[0].damage, all[1].damage));
        Assert.AreEqual((red.gameObject, blue.gameObject), (all[0].Target, all[0].from));
        Assert.AreEqual((blue.gameObject, null as GameObject), (all[1].Target, all[1].from));
        Assert.AreNotEqual(default(PlayerID), all[0].by);
        Assert.IsFalse(all[0].Verified);
        Assert.Greater(all[1].Tick, all[0].Tick, "Blue was struck once Red's was heard"); // (The match's first tick is 0)
        Assert.AreEqual((2, 9, 4), (structs.Count, structs[0].damage, structs[1].damage), "its struct, beside its class");
        Assert.AreEqual(all[0].by, structs[0].by);
        Assert.AreEqual(1, hud.flashes, "Blue's is not Red's");
        hud.enabled = false;
        red.Strike(1, null);
        yield return Until(() => all.Count == 3, "the third to be heard");
        Assert.AreEqual(1, hud.flashes, "it unsubscribed");
        PurrEvents.Unsubscribe<Hit>(Every);
        PurrEvents.Unsubscribe<Data.Hit>(Value);
    }

    [UnityTest]
    public IEnumerator TheBlowThatKillsItIsHeard()
    {
        var heard = new List<string>();
        blue.Subscribe<Hit>(hit => heard.Add("blue " + hit.damage + (hit.Target != null ? " on " + hit.Target.name : "")));
        blue.Subscribe<Events.Destroyed>(() => heard.Add("destroyed"));
        blue.Strike(30, null);
        yield return Until(() => blue == null || !Shown(blue), "Blue to fall");
        yield return Frames(3);
        CollectionAssert.AreEquivalent(new[] { "blue 30 on Blue", "destroyed" }, heard);
    }

    [UnityTest]
    public IEnumerator TheMatchsEventIsHeardAndItsCommandCalledWithNoEntity()
    {
        hud.Again();
        yield return Until(() => hud.rounds == 1 && hud.verified == 1, "the round to end");
        hud.Again();
        yield return Until(() => hud.rounds == 2 && hud.verified == 2, "...and the next");
        Assert.AreEqual(0, hud.flashes);
    }

    [UnityTest]
    public IEnumerator ACommandWithNoEntityToGoToSaysSo()
    {
        var lone = new GameObject("Lone").AddComponent<Player>();
        LogAssert.Expect(LogType.Error, "Purr: `Duel.Heal` wasn't sent, because Lone isn't in the running match. Call it on an object that is: one of the open scene's, or one the match spawned, not its prefab.");
        lone.Heal(5);
        lone.Heal(5); // (Said once)
        Object.DestroyImmediate(PurrRunner.current.gameObject);
        LogAssert.Expect(LogType.Warning, "Purr: `Duel.Heal` was called with no match running, so it wasn't sent.");
        lone.Heal(5);
        Object.Destroy(lone.gameObject);
        yield return null;
    }
}
