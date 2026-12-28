// dev.purrnet.cheetah.generated's own types from a script, in a match of the Arena scene (Assets/Game/Notebooks.purr):
// a local singleton of the game's .purr written whole as its data struct, its text and list among its fields; a local
// entity its view spawns, shown through a view rule the script adds to the runner; and a command holding a list, sent
// as its class. An assembly of its own that references the generated one, compiled only once purr wrote it
// (versionDefines: a first build's compile has no such package yet, and an error there would stop the build).

using System.Collections;
using System.Collections.Generic;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Authoring = PurrNet.Cheetah.Authoring;
using Game = PurrNet.Cheetah.Game;
using Object = UnityEngine.Object;

namespace Identities.Tests.Generated
{
    public class GeneratedTypesTests
    {
        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return SceneManager.LoadSceneAsync("Assets/Scenes/Arena.unity", LoadSceneMode.Single);
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            runner = new GameObject("Purr").AddComponent<PurrRunner>();
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            runner.Request(PurrRequest.Start);
            yield return Until(() => runner.Get<Game.Notebook>().heard == 1, 30, "the Notebook's view to answer a notebook nothing wrote");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static IEnumerator Until(System.Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        // Written whole from what was got, it is the simulation's own local singleton: the view reads it there and
        // answers, and it reads back as written, its text and list too
        [UnityTest]
        public IEnumerator ADataStructOfTheGamesPurrIsWrittenWithItsTextAndList()
        {
            var notebook = runner.Get<Game.Notebook>();
            Assert.AreEqual(0, notebook.put, "nothing wrote it yet");
            Assert.IsEmpty(notebook.note ?? "");
            Assert.AreEqual(0, notebook.steps?.Count ?? 0);
            notebook.put = 3;
            notebook.note = "four";
            notebook.steps = new List<int> { 1, 2 };
            Assert.IsTrue(runner.Set(notebook), "a local singleton of the game's .purr is written through the runner");
            yield return Until(() => runner.Get<Game.Notebook>().heard == 1 + 3 + 400 + 30000, 10, "the view to answer what the script wrote");
            var read = runner.Get<Game.Notebook>();
            Assert.AreEqual(3, read.put);
            Assert.AreEqual("four", read.note, "its text reads back as written");
            CollectionAssert.AreEqual(new[] { 1, 2 }, read.steps, "...and its list");

            // ...and written again from what was got: the list grown, the text emptied
            read.steps.Add(10);
            read.note = "";
            Assert.IsTrue(runner.Set(read));
            yield return Until(() => runner.Get<Game.Notebook>().heard == 1 + 3 + 130000, 10, "the view to answer the list grown and the text emptied");
            CollectionAssert.AreEqual(new[] { 1, 2, 10 }, runner.Get<Game.Notebook>().steps);
            Assert.IsEmpty(runner.Get<Game.Notebook>().note ?? "");
        }

        // A view rule added to the runner in Play shows the local entities with its component: the view spawns two
        // Glints when the script asks, each gets a GameObject of the rule's, where its Transform puts it, and its
        // component reads as the data struct and is written whole through its PurrEntity
        [UnityTest]
        public IEnumerator ALocalEntityIsShownThroughAViewRuleThatNamesItsComponent()
        {
            var shape = new GameObject("Glint's shape");
            shape.transform.position = new Vector3(0, -500, 0);
            var rule = new PurrViewRule { match = "Glint", prefab = shape };
            runner.views.Add(rule);
            try
            {
                var notebook = runner.Get<Game.Notebook>();
                notebook.glints = 2;
                Assert.IsTrue(runner.Set(notebook));
                yield return Until(() => runner.Get<Game.Notebook>().lit == 2, 10, "the view to spawn two glints");
                GameObject last = null;
                yield return Until(() => (last = runner.GameObjectOf(runner.Get<Game.Notebook>().glint)) != null, 10, "the last glint's GameObject, made by the rule");
                var view = last.GetComponent<PurrEntity>();
                Assert.IsNotNull(view, "it shows its entity");
                Assert.IsTrue(view.showing);
                Assert.IsTrue(view.local, "...a local entity");
                Assert.AreNotSame(shape, last, "the rule's GameObject is copied for it");
                Assert.AreEqual(14, view.Get<Game.Glint>().level, "its component reads as the data struct");
                Assert.AreEqual(new Vector3(2, 40, 0), last.transform.position, "...where its Transform puts it");
                var shown = 0;
                // (This assembly has no game beside it, so not its SceneObjects: Unity 6000.5 has the search with no
                // sort mode and says the one with it is obsolete, and the editors before it have that one alone)
#if UNITY_6000_5_OR_NEWER
                var entities = Object.FindObjectsByType<PurrEntity>();
#else
                var entities = Object.FindObjectsByType<PurrEntity>(FindObjectsSortMode.None);
#endif
                foreach (var each in entities)
                {
                    if (each.showing && each.local && each.TryGet<Game.Glint>(out _)) shown++;
                }
                Assert.AreEqual(2, shown, "both glints are shown");

                Assert.IsTrue(view.Set(new Game.Glint { level = 99 }), "a local entity's component is written whole");
                yield return Until(() => view.Get<Game.Glint>().level == 99, 10, "the written level to read back");
            }
            finally
            {
                runner.views.Remove(rule);
                Object.Destroy(shape);
            }
        }

        // A command holding a list, sent from plain C# as its class: the match's handler gets the list whole, an empty
        // one, and one of a hundred
        [UnityTest]
        public IEnumerator ACommandHoldingAListIsSentFromCSharpAsItsClass()
        {
            var before = runner.Get<Game.Stashed>();
            Assert.IsTrue(runner.Send(new Authoring.Stash { steps = new List<int> { 4, 5, 6 } }), "a command of the running build's, in a match");
            yield return Until(() => runner.Get<Game.Stashed>().calls == before.calls + 1, 10, "the match to run the command");
            Assert.AreEqual(3, runner.Get<Game.Stashed>().count, "the list came whole");
            Assert.AreEqual(before.sum + 15, runner.Get<Game.Stashed>().sum);

            Assert.IsTrue(runner.Send(new Authoring.Stash()), "...and one with its list left empty");
            yield return Until(() => runner.Get<Game.Stashed>().calls == before.calls + 2, 10, "the match to run the empty one");
            Assert.AreEqual(0, runner.Get<Game.Stashed>().count);

            var hundred = new List<int>();
            for (var i = 0; i < 100; i++) hundred.Add(i);
            Assert.IsTrue(runner.Send(new Authoring.Stash { steps = hundred }));
            yield return Until(() => runner.Get<Game.Stashed>().calls == before.calls + 3, 10, "the match to run the one of a hundred");
            Assert.AreEqual(100, runner.Get<Game.Stashed>().count);
            Assert.AreEqual(before.sum + 15 + 4950, runner.Get<Game.Stashed>().sum);
        }
    }
}
