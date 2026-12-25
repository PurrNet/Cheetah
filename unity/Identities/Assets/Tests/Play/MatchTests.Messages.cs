// Unity's messages under their own names, once marked (`[Simulate] void Update()`, and `FixedUpdate` beside it): the
// simulation runs them for the entity, and Unity, which sends a message to whatever method has its name, finds none
// to call: the package's post-processor left each a name of its own (Editor/CodeGen/IdentityMessages.cs). The
// handlers of the entity's moments (`[On<Events.EarlySpawned>] void OnEarlySpawned(EarlySpawned e)`, `OnEnabled`, `OnSpawned`) have names
// Unity sends nothing to, are renamed as every method the simulation runs is (`<Purr>OnEnabled`), and run as Unity's
// Awake, OnEnable and Start would.

using System;
using System.Collections;
using System.Reflection;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Identities.Tests
{
    public partial class MatchTests
    {
        const BindingFlags Declared = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly;

        static readonly string[] MarkedMessages = { "Update", "FixedUpdate" };
        static readonly string[] Moments = { "OnEarlySpawned", "OnEnabled", "OnSpawned" };
        static readonly string[] Counted = { "woke", "enabledAt", "started", "updates", "steps" };

        // A field of a simulated class as the C# object has it, read without a line of code that loads it: no code
        // reads these, so nothing stores the match's values in them, and what they hold is what C# itself wrote
        static int Held(Spinner spinner, string field) => (int)typeof(Spinner).GetField(field).GetValue(spinner);

        [UnityTest]
        public IEnumerator UnityCallsNoMarkedMessageAndTheSimulationRunsEach()
        {
            // The class has no method under a name Unity sends a message to, and has each under the simulation's own
            foreach (var message in MarkedMessages)
            {
                Assert.IsNull(typeof(Spinner).GetMethod(message, Declared), $"Unity finds a {message} to call on Spinner");
                Assert.IsNotNull(typeof(Spinner).GetMethod("<Purr>" + message, Declared), $"Spinner's {message} is there under the simulation's name for it");
            }
            // ...nor any of the moments' messages, whose handlers are there under their own names
            foreach (var message in new[] { "Awake", "OnEnable", "Start" })
                Assert.IsNull(typeof(Spinner).GetMethod(message, Declared), $"Unity finds a {message} to call on Spinner");
            foreach (var handler in Moments)
                Assert.IsNotNull(typeof(Spinner).GetMethod("<Purr>" + handler, Declared), $"Spinner's {handler} is there under the simulation's name for it");
            // A plain script's are Unity's still
            Assert.IsNotNull(typeof(Probe).GetMethod("Awake", Declared));
            Assert.IsNotNull(typeof(Probe).GetMethod("Update", Declared));

            // The simulation ran each for the scene's Turner, in the order of Unity's Awake, OnEnable, then Start
            yield return Until(() => IntOf(turner, "Identities.Spinner", "started") != int.MinValue, 10, "the packet to have the Turner's Spinner");
            Assert.AreEqual(1, IntOf(turner, "Identities.Spinner", "woke"), "OnEarlySpawned ran once, as the entity was spawned");
            Assert.AreEqual(2, IntOf(turner, "Identities.Spinner", "enabledAt"), "OnEnabled ran after OnEarlySpawned");
            Assert.AreEqual(3, IntOf(turner, "Identities.Spinner", "started"), "OnSpawned ran after both");

            // Update and FixedUpdate run once a tick, however many frames Unity draws: over a second's ticks each
            // counts exactly the ticks that passed (a batch editor runs thousands of frames a second)
            var tick = runner.packet.Tick;
            var updates = IntOf(turner, "Identities.Spinner", "updates");
            var steps = IntOf(turner, "Identities.Spinner", "steps");
            Assert.AreEqual(updates, steps);
            var frames = 0;
            yield return Until(() =>
            {
                frames++;
                return runner.packet.Tick >= tick + 30;
            }, 15, "thirty ticks to pass");
            var passed = (int)(runner.packet.Tick - tick);
            Assert.AreEqual(updates + passed, IntOf(turner, "Identities.Spinner", "updates"), $"Update ran once a tick for {passed} ticks, over {frames} frames");
            Assert.AreEqual(steps + passed, IntOf(turner, "Identities.Spinner", "steps"), "FixedUpdate ran once a tick");
            Assert.AreEqual(1, IntOf(turner, "Identities.Spinner", "woke"), "OnEarlySpawned ran once");
            Assert.AreEqual(3, IntOf(turner, "Identities.Spinner", "started"), "OnSpawned ran once");
            Debug.Log($"[measured] a [Simulate] Update, Unity {Application.unityVersion}: {passed} runs in {passed} ticks while Unity ran {frames} frames");

            // Unity called none of them on the scene's object, which woke, was enabled, started and has been updated
            // every frame since the scene loaded: the C# fields are as the scene made them. (No code reads a field of
            // Spinner: were one read in plain C#, in a test too, the class's fill would store the match's counts here.)
            var placed = turner.GetComponent<Spinner>();
            foreach (var field in Counted)
                Assert.AreEqual(0, Held(placed, field), $"C# ran the code that counts `{field}` on the scene's Turner: Unity called a marked message or a handler (or plain C# now reads a field of Spinner, whose fill then stores them all: read none in code)");

            // ...nor on an object made here, which no entity is shown through: Unity wakes it as it is made and
            // updates it every frame, as the plain script beside it says, and no marked message runs
            var made = new GameObject("Made");
            var spinner = made.AddComponent<Spinner>();
            var probe = made.AddComponent<Probe>();
            Assert.AreEqual(1, probe.awakes, "Unity woke the plain script as it was added");
            var before = probe.updates;
            for (var i = 0; i < 10; i++) yield return null;
            yield return new WaitForFixedUpdate();
            yield return new WaitForFixedUpdate();
            Assert.Greater(probe.updates, before, "Unity updates the object's scripts");
            foreach (var field in Counted) Assert.AreEqual(0, Held(spinner, field), $"C# ran the code that counts `{field}` on an object Unity made: Unity called a marked message or a handler");
            Object.Destroy(made);
            yield return null;
        }

        [UnityTest]
        public IEnumerator StartSceneObjectsHearLocalSpawnedAndSubscriptions()
        {
            // Build Settings' first scene (Arena) ran in purr_world_start: its Turner's Spinner heard local Spawned
            // (predicted and verified) and Shown at the host's first world
            yield return Until(() => Seen.spinnerLocalSpawned > 0 && Seen.spinnerVerifiedSpawned > 0 && Seen.spinnerLocalShown > 0, 10,
                "Turner's Spinner in Build Settings' first scene to hear local Spawned, verified Spawned and Shown");
            Assert.AreEqual(1, Seen.spinnerLocalSpawned, "[On<Events.Spawned>, Local] ran once for the start scene's Spinner");
            Assert.AreEqual(1, Seen.spinnerVerifiedSpawned, "[On<Events.Spawned>, Local, Verified] ran once for the start scene's Spinner");
            Assert.AreEqual(1, Seen.spinnerLocalShown, "[On<Events.Shown>, Local] ran once for the start scene's Spinner");

            // Plain-C# subscriptions registered before the runner starts also hear start-scene Spawned
            Object.Destroy(runner.gameObject);
            yield return null;
            Seen.Reset();
            yield return SceneManager.LoadSceneAsync(Arena, LoadSceneMode.Single);
            turner = GameObject.Find("Turner");
            var spinner = turner.GetComponent<Spinner>();
            int entitySpawned = 0, globalSpawned = 0;
            Action onEntity = () => entitySpawned++;
            Action onGlobal = () => globalSpawned++;
            spinner.Subscribe<Events.Spawned>(onEntity);
            PurrEvents.Subscribe<Events.Spawned>(onGlobal);
            try
            {
                PurrIdentities.RunnerForOpenScenes();
                runner = Object.FindAnyObjectByType<PurrRunner>();
                yield return Until(() => Shown(turner) && entitySpawned > 0 && globalSpawned > 0, 15,
                    "plain-C# entity and global Spawned subscriptions to fire for start-scene objects");
                Assert.AreEqual(1, entitySpawned, "identity.Subscribe<Events.Spawned> ran once for Turner");
                Assert.GreaterOrEqual(globalSpawned, 1, "PurrEvents.Subscribe<Events.Spawned> ran for start-scene objects");
                Assert.AreEqual(1, Seen.spinnerLocalSpawned);
                Assert.AreEqual(1, Seen.spinnerVerifiedSpawned);
            }
            finally
            {
                spinner.Unsubscribe<Events.Spawned>(onEntity);
                PurrEvents.Unsubscribe<Events.Spawned>(onGlobal);
            }
        }

        [UnityTest]
        public IEnumerator AsyncLoadedSceneObjectsHearSpawnedShownAndViewLambda()
        {
            // Simulated Scene.Load(UnityEngine.Scenes.Stops) spawns Lantern on a match tick BEFORE Unity finishes
            // loading Stops.unity asynchronously: its View(() => ...), [On<Events.Spawned>, Local], verified Spawned
            // and [On<Events.Shown>, Local] must be held until Stops.unity binds and then delivered in full.
            var droppedBefore = PurrShown.Dropped;
            Assert.IsTrue(runner.SendCommand("LoadStopsScene", default(PurrEntityId), null), "LoadStopsScene command sent");
            Lantern lantern = null;
            yield return Until(() => (lantern = Object.FindAnyObjectByType<Lantern>()) != null && Shown(lantern.gameObject), 30,
                "Stops.unity to load asynchronously and bind its Lantern");
            yield return Until(() => lantern.spawned > 0 && Seen.lanternViewSpawned > 0 && Seen.lanternLocalSpawned > 0
                && Seen.lanternVerifiedSpawned > 0 && Seen.lanternLocalShown > 0, 15,
                "async-loaded Lantern to hear simulated Spawned, View(() => ...), local Spawned, verified Spawned and Shown");
            Assert.AreEqual(1, lantern.spawned, "simulated [On<Events.Spawned>] ran once for Lantern");
            Assert.AreEqual(1, Seen.lanternViewSpawned, "View(() => ...) in [On<Events.Spawned>] was deferred until Stops.unity bound and played once");
            Assert.AreEqual(1, Seen.lanternLocalSpawned, "[On<Events.Spawned>, Local] was deferred until Stops.unity bound and ran once");
            Assert.AreEqual(1, Seen.lanternVerifiedSpawned, "[On<Events.Spawned>, Local, Verified] was deferred until Stops.unity bound and ran once");
            Assert.AreEqual(1, Seen.lanternLocalShown, "[On<Events.Shown>, Local] was deferred until Stops.unity bound and ran once");
            Assert.AreEqual(droppedBefore, PurrShown.Dropped, "no View(() => ...) was dropped while Stops.unity loaded asynchronously");
        }
    }
}
