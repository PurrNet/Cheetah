// The editor's half of what a player is compared with (unity/tests/players.mjs): the match of Assets/Record's
// MatchRecord, played in the editor's Play and written down. A player built from this project writes the same match
// from its own run, and the two files are the same from the first tick both have.

using System;
using System.Collections;
using System.IO;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Identities.Tests
{
    public class RecordTests
    {
        [UnityTest]
        public IEnumerator TheMatchIsWrittenDownTickByTick()
        {
            yield return SceneManager.LoadSceneAsync("Assets/Scenes/Arena.unity", LoadSceneMode.Single);
            Seen.Reset(); // After the scene of the test before is gone: a Patient left poisoned there is seen to end with it
            PurrIdentities.RunnerForOpenScenes();
            var runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            // Where the players' test asks for it, or in the project's Library
            var path = Environment.GetEnvironmentVariable("PURR_MATCH_RECORD");
            if (string.IsNullOrEmpty(path)) path = Path.Combine(Directory.GetCurrentDirectory(), "Library", "PurrMatch", "editor.txt");
            var record = new GameObject("Match record").AddComponent<MatchRecord>();
            record.path = path;
            var started = Time.realtimeSinceStartup;
            while (!record.Done)
            {
                if (Time.realtimeSinceStartup - started > 150) Assert.Fail("the match record didn't end");
                yield return null;
            }
            Assert.IsNull(record.Failed, record.Failed);
            var text = File.ReadAllText(path);
            StringAssert.Contains($"\ntick {MatchRecord.LastTick} ", text, "every tick to the last is written");
            StringAssert.EndsWith("done\n", text);
            // The commands did what they do: two more balls flew while the third shot's was out, and the patient was
            // poisoned, cured and poisoned again
            StringAssert.Contains(" Ball(Clone) ", text);
            StringAssert.Contains(" age ", text);
            StringAssert.Contains(" poisoned", text);
            StringAssert.Contains("\n  seen 2 1 ", text);
            Object.Destroy(record.gameObject);
            Object.Destroy(runner.gameObject);
            yield return null;
        }
    }
}
