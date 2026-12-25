#if UNITY_EDITOR
using System;
using System.Collections;
using System.IO;
using ConsensusSprint;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using PurrNet.Transports;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;

public class SprintTests
{
    SprintMenu menu;
    string signals;
    PurrRunner runner;

    IEnumerator Wait(string action, Func<bool> ready)
    {
        double deadline = Time.realtimeSinceStartupAsDouble + 30;
        while (!ready())
        {
            if (Time.realtimeSinceStartupAsDouble > deadline || File.Exists(Path.Combine(signals, "abort")))
                Assert.Fail($"Waiting for {action}, {menu.manager.clientState} tick {runner.status.verifiedTick}, {menu.status.text} {runner.message}");
            yield return null;
        }
    }

    [UnityTest]
    public IEnumerator Race()
    {
        bool creator = Environment.GetEnvironmentVariable("PURR_CONSENSUS_ROLE") == "creator";
        signals = Environment.GetEnvironmentVariable("PURR_CONSENSUS_SIGNALS");
        string opened = Path.Combine(signals, "open");
        string scored = Path.Combine(signals, "scored");
        string left = Path.Combine(signals, "left");
        string reclaimed = Path.Combine(signals, "reclaimed");
        string ready = Path.Combine(signals, "ready");
        yield return SceneManager.LoadSceneAsync("ConsensusSprint");
        menu = UnityEngine.Object.FindAnyObjectByType<SprintMenu>();
        runner = UnityEngine.Object.FindAnyObjectByType<PurrRunner>();
        if (runner == null) runner = new GameObject("Purr").AddComponent<PurrRunner>();
        Assert.AreEqual("https://purrtransport.purrservers.com/", menu.transport.masterServer);
        Assert.IsFalse(menu.transport.hasProjectKey);
        Assert.AreEqual(ConnectionState.Disconnected, menu.manager.clientState);
        if (Environment.GetEnvironmentVariable("PURR_CONSENSUS_CASE") == "unsupported")
        {
            Assert.IsFalse(menu.enabled);
            Assert.IsFalse(menu.create.interactable || menu.join.interactable);
            StringAssert.Contains("Update PurrNet", menu.status.text);
            Assert.AreEqual(ConnectionState.Disconnected, menu.manager.serverState);
            yield break;
        }
        string local = "http://127.0.0.1:" + Environment.GetEnvironmentVariable("PURR_CONSENSUS_PORT") + "/";
        // Earlier Consensus betas have a separate serialized endpoint.
        using (var serialized = new UnityEditor.SerializedObject(menu.transport))
        {
            var address = serialized.FindProperty("_consensusUrl") ?? serialized.FindProperty("_masterServer");
            address.stringValue = local;
            serialized.ApplyModifiedPropertiesWithoutUndo();
        }
        menu.room.text = "sprint";
        if (creator)
        {
            yield return Wait("guest editor", () => File.Exists(ready));
            menu.create.onClick.Invoke();
            yield return Wait("first lane", () => menu.manager.isClient && menu.race.blueHere);
            Assert.IsFalse(menu.sprint.interactable);
            File.WriteAllText(opened, "");
        }
        else
        {
            File.WriteAllText(ready, "");
            yield return Wait("room creation", () => File.Exists(opened));
            menu.join.onClick.Invoke();
        }
        yield return Wait("both players", () => menu.sprint.interactable);
        Assert.IsFalse(menu.manager.isServer);
        var player = menu.manager.localPlayer;
        Assert.AreEqual(creator ? menu.race.blue : menu.race.gold, player);
        menu.sprint.onClick.Invoke();
        yield return Wait("both first steps", () => menu.race.blueSteps == 1 && menu.race.goldSteps == 1);
        if (creator)
        {
            File.WriteAllText(scored, "");
            yield return Wait("guest exit", () => !menu.sprint.interactable && !menu.race.goldHere);
            File.WriteAllText(left, "");
            yield return Wait("guest return", () => menu.sprint.interactable && File.Exists(reclaimed));
            for (int step = 2; step <= SprintRace.FinishLine; step++)
            {
                menu.sprint.onClick.Invoke();
                if (step < SprintRace.FinishLine)
                    yield return Wait("blue step " + step, () => menu.race.blueSteps == step);
            }
        }
        else
        {
            yield return Wait("creator saw my step", () => File.Exists(scored));
            menu.leave.onClick.Invoke();
            yield return Wait("leave", () => menu.join.interactable && File.Exists(left));
            menu.join.onClick.Invoke();
            yield return Wait("reclaim lane", () => menu.sprint.interactable);
            Assert.AreEqual(player, menu.manager.localPlayer);
            Assert.AreEqual(1, menu.race.goldSteps);
            File.WriteAllText(reclaimed, "");
        }
        yield return Wait("verified finish", () => !string.IsNullOrEmpty(menu.Result));
        Assert.AreEqual("Blue wins!", menu.Result);
        yield return Wait("match closed", () => menu.manager.clientState == ConnectionState.Disconnected);
        Assert.AreEqual("10 / 10", menu.blueScore.text);
        Assert.AreEqual("1 / 10", menu.goldScore.text);
    }
}
#endif
