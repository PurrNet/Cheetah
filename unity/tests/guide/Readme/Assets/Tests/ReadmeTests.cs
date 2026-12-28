using System.Collections;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;

// The first game (Documentation~/getting-started.md), played: its cube is there, and the right arrow moves it. Its scripts are in no assembly of
// their own, as a first script is, so they're found by name.
public class ReadmeTests
{
    bool right;

    void Press(ref PurrEmbedInput input)
    {
        if (right) input.Hold("rightArrow");
    }

#if UNITY_6000_5_OR_NEWER // (which has the search with no sort mode, and says the one with it is obsolete)
    static Component Cube => Object.FindObjectsByType<SimulatedIdentity>().FirstOrDefault(one => one.GetType().Name == "Mover");
#else
    static Component Cube => Object.FindObjectsByType<SimulatedIdentity>(FindObjectsSortMode.None).FirstOrDefault(one => one.GetType().Name == "Mover");
#endif

    [UnityTest]
    public IEnumerator TheRightArrowMovesTheCube()
    {
        yield return SceneManager.LoadSceneAsync("SampleScene");
        var runner = Object.FindAnyObjectByType<PurrRunner>();
        if (runner == null) runner = new GameObject("Purr").AddComponent<PurrRunner>();
        runner.editInput += Press;
        if (runner.state == PurrSessionState.Offline) runner.Request(PurrRequest.Start);
        var until = Time.realtimeSinceStartup + 20;
        var port = System.Environment.GetEnvironmentVariable("GUIDE_SERVER_PORT");
        if (!string.IsNullOrEmpty(port))
        {
            Session.Connect("127.0.0.1/0", int.Parse(port));
            while (runner.state != PurrSessionState.Connected || runner.status.server != 0 || string.IsNullOrEmpty(runner.room))
            {
                Assert.Less(Time.realtimeSinceStartup, until, $"joining the dedicated server: {runner.message}");
                yield return null;
            }
            Assert.That(runner.room, Does.Match(@"^127\.0\.0\.1/[1-9][0-9]*$"));
        }
        while (Cube == null)
        {
            Assert.Less(Time.realtimeSinceStartup, until, $"a cube was made for the host: {runner.message}");
            yield return null;
        }
        Assert.AreEqual(0, Cube.transform.position.x, 0.01f, "it starts in the middle");
        right = true;
        while (Cube.transform.position.x < 2)
        {
            Assert.Less(Time.realtimeSinceStartup, until, $"the right arrow moves it: it's at {Cube.transform.position}");
            yield return null;
        }
        Object.Destroy(runner.gameObject);
        yield return null;
    }
}
