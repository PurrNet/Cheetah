// Unity's SceneManager in simulated code: a load is the match's, and what has no match
// meaning is refused in words that say what to write: Unity's scenes as this machine holds them (a scene's objects,
// its active scene set), sceneLoaded, what an AsyncOperation is set or read for, and a load from a view.

using System.Collections;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.SceneManagement;

public partial class Door : SimulatedIdentity
{
    public int opened;

    // The objects Unity has of a scene on this machine, asked
    [Simulate]
    void Ask()
    {
        if (SceneManager.GetActiveScene().rootCount > 1) // expect: PCS0108
            opened = 2;
        if (SceneManager.GetActiveScene().GetRootGameObjects().Length > 0) // expect: PCS0108
            opened = 0;
    }

    // Heard when Unity loads one, by a method and by a lambda
    [Simulate]
    void Hear() => SceneManager.sceneLoaded += Loaded; // expect: PCS0108

    [Simulate]
    void HearInline() => SceneManager.sceneLoaded += (scene, mode) => opened = 1; // expect: PCS0108

    void Loaded(UnityEngine.SceneManagement.Scene scene, LoadSceneMode mode) { }

    // Unity's scenes changed as this machine holds them
    [Simulate]
    void Activate() => SceneManager.SetActiveScene(SceneManager.GetSceneByName("Level2")); // expect: PCS0108

    // What an operation is set or read for
    [Command]
    public void Open([Sender] PlayerID sender = default) => StartCoroutine(Opening());

    IEnumerator Opening()
    {
        var op = SceneManager.LoadSceneAsync("Level2");
        op.allowSceneActivation = false; // expect: PCS0108
        if (op.isDone) // expect: PCS0108
            opened = 3;
        yield return op;
    }

    // What a load gives, read where nothing waits for it
    [Simulate]
    void Keep() => opened = SceneManager.LoadSceneAsync("Level2").priority; // expect: PCS0108

    // A load from this machine's lines
    [Simulate]
    void Shown() => View(() => SceneManager.LoadScene("Hud")); // expect: PCS0553
}
