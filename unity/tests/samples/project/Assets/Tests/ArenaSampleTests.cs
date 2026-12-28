using System.Collections;
using Arena;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;

public class ArenaSampleTests
{
    PurrRunner runner;
    string held;

    // Unity's search in no order, by the call the editor has: from Unity 6000.5 on the one with a sort mode is obsolete
    static T[] All<T>() where T : Object
    {
#if UNITY_6000_5_OR_NEWER
        return Object.FindObjectsByType<T>();
#else
        return Object.FindObjectsByType<T>(FindObjectsSortMode.None);
#endif
    }

    void Press(ref PurrEmbedInput input)
    {
        if (held != null) input.Hold(held);
    }

    IEnumerator Open(string scene)
    {
        yield return SceneManager.LoadSceneAsync(scene);
        runner = Object.FindAnyObjectByType<PurrRunner>();
        if (runner == null) runner = new GameObject("Purr").AddComponent<PurrRunner>();
        runner.editInput += Press;
        if (runner.state == PurrSessionState.Offline) runner.Request(PurrRequest.Start);
        Assert.IsTrue(runner.running, $"the match runs: {runner.message}");
    }

    [UnityTearDown]
    public IEnumerator Close()
    {
        held = null;
        runner.editInput -= Press;
        Object.Destroy(runner.gameObject);
        yield return null;
    }

    IEnumerator Mine(System.Action<Player> found)
    {
        var until = Time.realtimeSinceStartup + 10;
        while (true)
        {
            Assert.Less(Time.realtimeSinceStartup, until, "a player was made for the host");
            foreach (var p in All<Player>())
                if (p.isOwner) { found(p); yield break; }
            yield return null;
        }
    }

    // Nothing is drawn here, so a pink sample is found by its shaders: Unity's own materials are each for one pipeline
    [UnityTest]
    public IEnumerator EverythingIsDrawnWithTheSamplesOwnShader()
    {
        yield return Open("Arena");
        Player me = null;
        yield return Mine(p => me = p);
        var drawn = new System.Collections.Generic.List<Renderer>(All<Renderer>());
        drawn.AddRange(me.projectilePrefab.GetComponentsInChildren<Renderer>(true));
        drawn.AddRange(me.projectilePrefab.hitEffect.GetComponentsInChildren<Renderer>(true));
        Assert.Greater(drawn.Count, 12, "the arena, the player, a shot and its effect");
        foreach (var renderer in drawn)
            Assert.AreEqual("PurrNet Cheetah/Samples/Arena", renderer.sharedMaterial.shader.name, $"{renderer.name} is pink in URP or in the built-in pipeline");
#if UNITY_EDITOR
        Assert.IsFalse(UnityEditor.ShaderUtil.ShaderHasError(me.GetComponent<Renderer>().sharedMaterial.shader), "Arena.shader compiles");
#endif
    }

    [UnityTest]
    public IEnumerator TheWallStopsThePlayer()
    {
        yield return Open("Arena");
        Player me = null;
        yield return Mine(p => me = p);
        var from = me.transform.position.x;
        held = "d";
        yield return new WaitForSeconds(4);
        held = null;
        var x = me.transform.position.x;
        Assert.Greater(x, from + 10, "D moved the player right");
        Assert.Less(x, 10, "the east wall stopped it");
        Assert.AreEqual(me.transform.position.x, x);
    }

    [UnityTest]
    public IEnumerator HoldingSpaceFiresOncePerReload()
    {
        yield return Open("Arena");
        Player me = null;
        yield return Mine(p => me = p);
        held = "space";
        yield return new WaitForSeconds(1);
        held = null;
        var shots = All<Projectile>().Length;
        Assert.That(shots, Is.InRange(3, 4), "a shot every 0.3 s while Space is held");
        yield return new WaitForSeconds(2.5f);
        Assert.AreEqual(0, All<Projectile>().Length, "the wall or the time ended them");
    }

    [UnityTest]
    public IEnumerator ThreeHitsScoreAPointAndTheTargetRespawns()
    {
        yield return Open("ArenaTarget");
        Player me = null;
        yield return Mine(p => me = p);
        Player target = null;
        foreach (var p in All<Player>())
            if (p != me) target = p;
        Assert.IsNotNull(target, "the target");
        // Where the scene has it: the match starts with the scene the test loaded, never the build's first scene alone
        Assert.AreEqual(new Vector3(-4, 1, -7), target.spawnPoint, "the target's spawn point is where it stands in ArenaTarget");
        // Faces right, toward the target, one step
        held = "d";
        yield return new WaitForSeconds(0.05f);
        for (var i = 0; i < 3; i++)
        {
            held = "space";
            yield return new WaitForSeconds(0.1f);
            held = null;
            yield return new WaitForSeconds(0.5f);
        }
        Assert.AreEqual(1, me.score, $"three hits score a point (target health {target.health})");
        Assert.AreEqual(target.maxHealth, target.health, "the target came back with full health");
        Assert.AreEqual(new Vector3(-4, 1, -7), target.transform.position, "at its spawn point");
    }
}
