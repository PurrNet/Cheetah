// Long work on the game's worker threads, in a real editor: the Crate's [Worker] methods
// (Assets/Game/Views/Crate.cs) are the running game's own, started by a call from this machine's C# and awaited. The
// Crate's [View] that waits goes on in a later frame with what its worker made, and isn't called while it waits; plain
// C# awaits the same workers, hands them a list, text and an array, and gets a struct and an `int?` back; a task is
// cancelled; and after a match ends, a compiled worker still runs asynchronously. What a view's object being destroyed
// does is the post-processor's test (unity/tests/weaver/Tests/Worked.cs).
// The scene is not in Build Settings, so it is opened by its path: these are an editor's tests.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Collections.Generic;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Crate = Views.Crate;
using Object = UnityEngine.Object;
using Planks = Views.Planks;

namespace Identities.Tests
{
    public class WorkerWriterTests
    {
        [Test]
        public unsafe void ReuseWriterAcrossDifferentFixedAndVariableSizes()
        {
            var writer = new PurrLocalWriter(null);
            writer.BeginField(4);
            writer.Reserve(8, out _);
            writer.Bytes(out _);
            // The previous held buffer is smaller than the new fixed part alone.
            var value = writer.BeginField(4096);
            value[4095] = 123;
            var packet = writer.Bytes(out var size);
            Assert.AreEqual(4100u, size);
            Assert.AreEqual(123, packet[4095]);
            Assert.AreEqual(0u, *(uint*)(packet + 4096));

            foreach (int count in new[] { 1, 16, 17, 1 })
            {
                value = writer.BeginField(8192);
                value[0] = 37;
                for (int i = 0; i < count; i++)
                {
                    writer.Reserve(1024, out int offset);
                    writer.HeldAt(offset)[1023] = (byte)(i + 1);
                }
                packet = writer.Bytes(out size);
                Assert.AreEqual(37, packet[0]);
                var table = (uint*)(packet + 8192);
                Assert.AreEqual((uint)count, table[0]);
                int prefix = 8192 + 4 + 8 * count;
                Assert.AreEqual((uint)(prefix + count * 1024), size);
                for (int i = 0; i < count; i++)
                {
                    Assert.AreEqual((uint)(1024 * i), table[1 + 2 * i]);
                    Assert.AreEqual(1024u, table[2 + 2 * i]);
                    Assert.AreEqual(i + 1, packet[prefix + 1024 * i + 1023]);
                }
            }
        }
    }

    public class WorkersTests
    {
        const string Scene = "Assets/Scenes/Views.unity";

        PurrRunner runner;
        Crate crate;

        // What this file's plain C# got back, and the frame it went on in
        Planks? sawn;
        int? knot;
        bool knotted;
        int wentOn;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            sawn = null;
            knot = null;
            knotted = false;
            wentOn = 0;
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            crate = Object.FindAnyObjectByType<Crate>();
            Assert.IsNotNull(crate, "the Views scene has the Crate");
            PurrIdentities.RunnerForOpenScenes();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => crate.TryGetComponent<PurrEntity>(out var view) && view.showing, 30, "the match to show the Crate");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        // Waits for `done`, by the clock
        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        async void Saw(int knocks, List<int> grain)
        {
            sawn = await Crate.Saw(knocks, grain);
            wentOn = Time.frameCount;
        }

        async void Knot(PurrTask<int?> task)
        {
            knot = await task;
            knotted = true;
        }

        [UnityTest]
        public IEnumerator AViewThatWaitsGoesOnWithWhatItsWorkerMade()
        {
            // [View] async PurrTask ShowPlanks() { ...; var sawn = await Saw(from, new List<int> { 1, 2, 3 }); ... }
            yield return Until(() => crate.sawnFor == 1, 10, "the Crate's [View] to go on with its planks");
            Assert.AreEqual(2 + 4 + 6, crate.planks, "the game's worker made them: each length doubled, with no knock yet");
            Assert.AreEqual(1, crate.saws, "the view began once: it isn't called while it waits");
            for (var i = 0; i < 5; i++) yield return null;
            Assert.AreEqual(1, crate.saws, "...and with its planks sawn for these knocks it starts no worker");
            // A knock, and the view saws again from the match's state
            crate.Knock(1);
            yield return Until(() => crate.sawnFor == 2, 10, "the Crate's [View] to saw again after the knock");
            Assert.AreEqual(1, crate.knocks);
            Assert.AreEqual(3 + 5 + 7, crate.planks, "each length doubled, and the one knock");
            Assert.AreEqual(2, crate.saws, "the view began once more");
        }

        [UnityTest]
        public IEnumerator PlainCSharpAwaitsAWorker()
        {
            var grain = new List<int> { 3, 4 };
            var began = Time.frameCount;
            Saw(5, grain);
            grain[0] = 900; // The worker has its own copy
            Assert.IsNull(sawn, "the work is the game's, on its worker threads: the call waits for it");
            yield return Until(() => sawn.HasValue, 10, "the worker's planks to come back");
            Assert.Greater(wentOn, began, "the result came back in a later frame, on Unity's thread");
            Assert.AreEqual(2, sawn.Value.count);
            CollectionAssert.AreEqual(new[] { 11, 13 }, sawn.Value.lengths, "a struct with a list in it, from the values the call was given");
        }

        [UnityTest]
        public IEnumerator AWorkerTakesTextAndAnArrayAndMayFindNothing()
        {
            // [Worker(WorkerPriority.Background)] static PurrTask<int?> Knot(string grain, int[] rings)
            Knot(Crate.Knot("oak", new[] { 7, 3, 9 }));
            yield return Until(() => knotted, 10, "the worker to find the ring");
            Assert.AreEqual(1, knot, "the ring as long as the text");
            knotted = false;
            Knot(Crate.Knot("birch", new[] { 7, 3, 9 }).With(WorkerPriority.Urgent));
            yield return Until(() => knotted, 10, "the worker to find no ring");
            Assert.IsNull(knot, "an `int?` with nothing in it");
        }

        [UnityTest]
        public IEnumerator ATaskCancelledNeverGoesOn()
        {
            var task = Crate.Knot("oak", new[] { 3 });
            task.Cancel();
            Knot(task);
            // Another worker's result comes back meanwhile: the game still works
            Saw(0, new List<int> { 1 });
            yield return Until(() => sawn.HasValue, 10, "a worker started after the cancelled one");
            for (var i = 0; i < 5; i++) yield return null;
            Assert.IsFalse(knotted, "what awaited the cancelled task didn't go on");
        }

        [UnityTest]
        public IEnumerator AWorkerCanStartAfterTheRunnerStops()
        {
            Object.Destroy(runner.gameObject);
            yield return null;
            Saw(1, new List<int> { 2 });
            Assert.IsFalse(sawn.HasValue, "the call returns before the standalone worker finishes");
            yield return Until(() => sawn.HasValue, 10, "the independent worker after the match");
            CollectionAssert.AreEqual(new[] { 5 }, sawn.Value.lengths);
        }
    }
}
#endif
