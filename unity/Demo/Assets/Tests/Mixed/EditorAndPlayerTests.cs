// The editor and a built player in one match (unity/tests/demo.mjs --only mixed): the editor's Play is a debug build
// and the player a release, and the two are one simulation. The runner starts this test and the player together:
// DEMO_ROLE says which side the editor is (host or join), and the two sides talk through DEMO_OUT and DEMO_PEER as two
// players do (Check/DemoCheck.cs). With `refuse` (--only refused) the editor's game was edited after the player was
// built: the editor hosts and turns the player away, saying so once in the Console, as a warning. Started by anything
// else, it is skipped.

using System;
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Demo.Tests
{
    public class EditorAndPlayerTests
    {
        [UnityTest, Timeout(600000)]
        public IEnumerator TheEditorPlaysOneMatchWithTheBuiltPlayer()
        {
            var role = Environment.GetEnvironmentVariable("DEMO_ROLE") ?? "";
            if (role != "host" && role != "join" && role != "refuse") Assert.Ignore("node unity/tests/demo.mjs --only mixed (or refused) starts it, with the built player beside it");
            // The host's line, a warning in the Console (an error would pause an editor with Error Pause on), said once:
            // the check counts it
            if (role == "refuse") LogAssert.Expect(LogType.Warning, DemoCheck.RefusedLine);
            yield return SceneManager.LoadSceneAsync("Arena", LoadSceneMode.Single);
            var check = DemoCheck.Begin(role);
            while (!check.Over) yield return null;
            Assert.IsNull(check.Failure, check.Failure);
        }

        // What outlives a scene: the check, the runner and the transport it keeps (DontDestroyOnLoad)
        [UnityTearDown]
        public IEnumerator Clear()
        {
            foreach (var name in new[] { "Demo check", "Network" })
            {
                var made = GameObject.Find(name);
                if (made != null) Object.Destroy(made);
            }
            var runner = Object.FindAnyObjectByType<PurrRunner>();
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }
    }
}
