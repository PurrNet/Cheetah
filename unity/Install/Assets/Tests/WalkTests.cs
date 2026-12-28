using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;

// Play, from the scene FirstScene.cs made: the match starts and the Walker walks. The Walker is the project's own
// script, in no assembly a test's can name, so it is found by its object's name and seen by where it is.
public class WalkTests
{
    [UnityTest]
    public IEnumerator PlayStartsTheMatchAndTheWalkerWalks()
    {
        yield return SceneManager.LoadSceneAsync("SampleScene", LoadSceneMode.Single);
        var walker = GameObject.Find("Walker");
        Assert.IsNotNull(walker, "the scene has its Walker");
        // Play from a scene with a simulated class makes its runner as the first scene loads, and a match starts when it
        // is asked for one. A test's first scene is the test runner's own, so the test makes the runner, as the package
        // would have, and asks
        var runner = Object.FindAnyObjectByType<PurrRunner>();
        if (runner == null) runner = new GameObject("Purr").AddComponent<PurrRunner>();
        Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the launch before this one made");
        if (runner.state == PurrSessionState.Offline) runner.Request(PurrRequest.Start); // (Older releases' started by itself)
        var from = walker.transform.position.x;
        var until = Time.realtimeSinceStartup + 30;
        while (!(Shown(walker) && walker.transform.position.x > from + 0.5f))
        {
            Assert.Less(Time.realtimeSinceStartup, until, $"the match showed the Walker and walked it within 30 seconds (it is at x {walker.transform.position.x}, from {from})");
            yield return null;
        }
        Object.Destroy(runner.gameObject);
        yield return null;
    }

    static bool Shown(GameObject item) => item.TryGetComponent<PurrEntity>(out var view) && view.showing;
}
