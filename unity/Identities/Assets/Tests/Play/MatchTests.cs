// A match of the identities project's game, played in Unity: the scene's placed objects are the simulation's
// entities, the simulation moves them, a command spawns the prefab, and what plain C# asks of a simulated class is
// answered from the match. Each test starts the scene and a runner of its own, and waits on the clock, not on frames:
// a batch editor with no graphics runs thousands of frames a second.

using System;
using System.Collections;
using System.Diagnostics;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using Unity.Profiling;
using UnityEngine;
using UnityEngine.Profiling;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Debug = UnityEngine.Debug;
using Entity = PurrNet.Cheetah.Entity;
using Object = UnityEngine.Object;

namespace Identities.Tests
{
    public partial class MatchTests
    {
        const string Arena = "Assets/Scenes/Arena.unity";

        PurrRunner runner;
        GameObject launcher, turner, tip, patient, scenery;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            Seen.Reset();
            yield return SceneManager.LoadSceneAsync(Arena, LoadSceneMode.Single);
            launcher = GameObject.Find("Launcher");
            turner = GameObject.Find("Turner");
            tip = GameObject.Find("Tip");
            patient = GameObject.Find("Patient");
            scenery = GameObject.Find("Scenery");
            Assert.IsNotNull(launcher, "the Arena scene has a Launcher");
            // As Play does from a scene with simulated classes and no runner of its own: one is made (Unity calls this
            // itself after the first scene loads, which in a test run is the test framework's own, empty one)
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            OwnRunners.Play();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(launcher) && Shown(turner) && Shown(tip) && Shown(patient), 30, "the match to show the scene's four placed objects");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static bool Shown(GameObject item)
        {
            return item.TryGetComponent<PurrEntity>(out var view) && view.showing;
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

        static IEnumerator Seconds(float seconds)
        {
            var started = Time.realtimeSinceStartup;
            while (Time.realtimeSinceStartup - started < seconds) yield return null;
        }

        static PurrEntityId IdOf(GameObject item) => item.GetComponent<PurrEntity>().entity.id;

        // The runner's field reaches the running game, which says what it can't be and goes on
        [UnityTest]
        public IEnumerator CorrectionSmoothing()
        {
            Assert.AreEqual(1f, runner.correctionSmoothing);
            yield return Until(() => runner.packet.Tick >= 5, 30, "the match to run");
            runner.correctionSmoothing = 0.5f;
            yield return null;
            LogAssert.Expect(LogType.Error, new System.Text.RegularExpressions.Regex("correction smoothing can't be -1, so it stays 0.5"));
            runner.correctionSmoothing = -1f;
            yield return null;
            yield return null;
            runner.correctionSmoothing = 1f;
            yield return null;
        }

        [UnityTest]
        public IEnumerator CheckpointBytesRestoreTheRunningMatch()
        {
            runner.SetDesyncCheck(true);
            yield return Until(() => runner.packet.Tick >= 10, 30, "the first ten ticks");
            var savedAt = runner.packet.Tick;
            var saved = runner.SaveCheckpoint(out var reason);
            Assert.IsNotNull(saved, reason);
            Assert.IsNotEmpty(saved);
            var id = IdOf(launcher);
            for (var pass = 0; pass < 3; pass++)
            {
                yield return Until(() => runner.packet.Tick >= savedAt + 60, 30, "the match to advance after saving");
                Assert.IsFalse(runner.LoadCheckpoint(Array.Empty<byte>(), out reason));
                Assert.IsNotEmpty(reason);
                Assert.IsFalse(runner.LoadCheckpoint(new byte[] { 1 }, out reason));
                Assert.IsNotEmpty(reason);
                Assert.IsNotNull(runner.SaveCheckpoint(), "a refused load should leave the match running");
                Assert.IsTrue(runner.LoadCheckpoint(saved, out reason), reason);
                yield return Until(() => runner.packet.Tick < savedAt + 60 && Shown(launcher), 30, "the restored scene");
                Assert.AreEqual(id, IdOf(launcher));
            }
            runner.SetDesyncCheck(false);
        }

        [UnityTest]
        public IEnumerator PlacedObjectsWithASimulatedClassAreEntities()
        {
            var launcherEntity = launcher.GetComponent<Launcher>().entity;
            var turnerEntity = turner.GetComponent<Spinner>().entity;
            var tipEntity = tip.GetComponent<Health>().entity;
            var patientEntity = patient.GetComponent<Health>().entity;
            foreach (var entity in new[] { launcherEntity, turnerEntity, tipEntity, patientEntity }) Assert.AreNotEqual(default(Entity), entity);
            Assert.AreNotEqual(launcherEntity, turnerEntity);
            Assert.AreNotEqual(turnerEntity, tipEntity);
            Assert.AreNotEqual(tipEntity, patientEntity);
            Assert.AreNotEqual(patientEntity, launcherEntity);
            // Two classes on one object are one entity's
            Assert.AreEqual(launcherEntity, launcher.GetComponent<Mover>().entity);
            // The entity is the one the runner shows through the object
            Assert.AreEqual(IdOf(launcher).birth, launcherEntity.birth);
            Assert.AreEqual(IdOf(launcher).lineage, launcherEntity.lineage);
            // An object with no simulated class is Unity's alone
            Assert.IsNull(scenery.GetComponent<PurrEntity>());
            // An entity under an entity stays under its parent's object
            Assert.AreSame(turner.transform, tip.transform.parent);
            // A scene with a runner gets no second one
            OwnRunners.Play();
            Assert.AreEqual(1, SceneObjects.All<PurrRunner>().Length);

            // A scene's object wakes as its scene loads, before the match that says which entity it is: its Awake and
            // OnEnable saw none. Once the match shows it, every Update of its scripts knows the entity, the runner's
            // own Update being the frame's first.
            var woke = patient.GetComponent<Probe>();
            Assert.AreEqual(1, woke.awakes);
            Assert.AreEqual(default(Entity), woke.awakeEntity, "Awake ran before the match had the object");
            Assert.AreEqual(default(Entity), woke.enableEntity);
            var updates = woke.updates;
            var knowing = woke.updatesWithEntity;
            for (var i = 0; i < 5; i++) yield return null;
            Assert.Greater(woke.updates, updates);
            Assert.AreEqual(woke.updates - updates, woke.updatesWithEntity - knowing, "each Update since knew the entity");
        }

        [UnityTest]
        public IEnumerator TheSimulationMovesTheirTransforms()
        {
            var from = launcher.transform.localPosition;
            var facing = turner.transform.localRotation;
            var tipFrom = tip.transform.position;
            yield return Until(() => launcher.transform.localPosition.x > from.x + 0.5f, 15, "the Launcher's Mover to move it half a unit");
            var moved = launcher.transform.localPosition - from;
            var turned = Quaternion.Angle(facing, turner.transform.localRotation);
            Assert.AreEqual(0f, moved.y, 1e-4f);
            Assert.AreEqual(0f, moved.z, 1e-4f);
            // The Mover goes a unit a second and the Spinner ninety degrees, of the same clock: degrees a unit is 90
            Assert.AreEqual(90f, turned / moved.x, 12f, $"turned {turned} degrees while moving {moved.x} units");
            // The Tip is an entity of its own under the Turner: where it stands under it doesn't change, where it is does
            Assert.Less(Vector3.Distance(tip.transform.localPosition, new Vector3(1, 0, 0)), 1e-4f);
            Assert.Greater(Vector3.Distance(tip.transform.position, tipFrom), 0.3f);
            Assert.AreEqual(new Vector3(-3, 0, 0), patient.transform.localPosition);
            Assert.AreEqual(new Vector3(0, -1, 0), scenery.transform.localPosition);
        }

        // An entity keeps Purr's Transform only where the game's code can reach it, which purrc decides.
        // Spinner and Mover write their entity's. Health never names its transform, so
        // the Patient, the Tip and the Core of each ball have none in the simulation. Such an entity's object is
        // Unity's to place: where its scene or its prefab has it under its parent, never written by the simulation, and
        // moved by an ancestor through Unity's own hierarchy.
        [UnityTest]
        public IEnumerator AnEntityWithNoTransformIsWhereUnityHasItAndIsNeverWritten()
        {
            Assert.IsTrue(HasRow(turner, "Transform"), "Spinner.Spin turns its entity's Transform");
            Assert.IsTrue(HasRow(launcher, "Transform"), "Mover.Move writes its entity's");
            Assert.IsFalse(HasRow(patient, "Transform"), "no code of the game's reaches the Patient's Transform");
            Assert.IsFalse(HasRow(tip, "Transform"), "nor the Tip's, under an entity that has one");
            // They are entities as any: their classes have the match's values
            yield return Until(() => IntOf(patient, "Identities.Health", "value") >= 50, 10, "the packet to have the Patient's Health");
            Assert.AreEqual(IntOf(patient, "Identities.Health", "value"), patient.GetComponent<Health>().value);
            // ...and stand where the scene has them
            Assert.AreEqual(new Vector3(-3, 0, 0), patient.transform.localPosition);
            Assert.AreEqual(new Vector3(1, 0, 0), tip.transform.localPosition);

            // Moved by plain code, an object with no Transform in the simulation stays where it was put, as nothing of
            // the simulation's writes it. One with a Transform is the simulation's, and is back as the simulation next
            // moves it: the Turner turns every tick (one that stands is CrowdTests').
            var hand = new Vector3(7, 7, 7);
            patient.transform.localPosition = hand;
            tip.transform.localPosition = new Vector3(2, 0, 0);
            turner.transform.localPosition = hand;
            var turned = turner.transform.localRotation;
            var tipWas = tip.transform.position;
            yield return Until(() => Quaternion.Angle(turned, turner.transform.localRotation) > 20, 15, "the Turner to turn twenty degrees more");
            Assert.AreEqual(hand, patient.transform.localPosition, "the simulation never wrote the Patient's Transform");
            Assert.AreEqual(new Vector3(2, 0, 0), tip.transform.localPosition, "nor the Tip's");
            Assert.AreEqual(new Vector3(3, 0, 0), turner.transform.localPosition, "the Turner's is the simulation's, which put it back as it turned it");
            Assert.Greater(Vector3.Distance(tip.transform.position, tipWas), 0.3f, "the Tip went round with the Turner, by Unity's hierarchy");

            // A spawned prefab's: the Core under each ball is an entity with none, the ball itself has one
            var from = launcher.transform.localPosition;
            launcher.GetComponent<Launcher>().Fire(new Vector3(0, 0, 1));
            Ball ball = null;
            yield return Until(() => (ball = Object.FindAnyObjectByType<Ball>()) != null, 10, "a Ball to be made for the shot");
            var made = ball.gameObject;
            var core = made.transform.Find("Core");
            Assert.IsNotNull(core, "the Ball prefab has a Core under it");
            yield return Until(() => Shown(core.gameObject), 10, "the match to show the ball's Core");
            Assert.IsTrue(HasRow(made, "Transform"), "a Ball flies by its Transform");
            Assert.IsFalse(HasRow(core.gameObject, "Transform"), "no code of the game's reaches a Core's Transform");
            var coreEntity = core.GetComponent<Health>().entity;
            Assert.AreNotEqual(default(Entity), coreEntity);
            Assert.AreNotEqual(ball.entity, coreEntity, "the Core is an entity of its own");
            float far = 0;
            yield return Until(() =>
            {
                if (!made.activeInHierarchy) return true;
                Assert.AreEqual(new Vector3(0, 0.5f, 0), core.localPosition, "the Core is where the prefab has it under its ball");
                far = Mathf.Max(far, Vector3.Distance(core.position, from + new Vector3(0, 0.5f, 0)));
                return false;
            }, 15, "the Ball to come home");
            Assert.Greater(far, 1f, "the Core went out with its ball");
        }

        [UnityTest]
        public IEnumerator ACommandSpawnsThePrefabWhichWakesPlacedAndKnowingItsEntity()
        {
            Assert.IsNull(Object.FindAnyObjectByType<Ball>(), "no ball before a shot");
            var at = launcher.transform.localPosition;
            Assert.IsTrue(runner.SendCommand("Identities.Launcher_Fire", IdOf(launcher), new object[] { new Vector3(0, 0, 1) }));
            Ball ball = null;
            yield return Until(() => (ball = Object.FindAnyObjectByType<Ball>()) != null, 10, "a Ball to be made for the shot");
            var probe = ball.GetComponent<Probe>();
            Assert.AreNotEqual(default(Entity), ball.entity);
            Assert.AreEqual(ball.entity, ball.GetComponent<Mover>().entity);
            Assert.IsTrue(ball.gameObject.activeInHierarchy);
            Assert.IsNull(ball.transform.parent, "a root entity's object is a root of the scene");
            Assert.AreEqual(SceneManager.GetActiveScene(), ball.gameObject.scene);
            Assert.AreEqual("Ball(Clone)", ball.name, "named as Instantiate names a copy");
            // Awake and OnEnable ran once, after the object was told its entity and stood where the simulation has
            // it: the prefab's own place is (100, 100, 100)
            Assert.AreEqual(1, probe.awakes);
            Assert.AreEqual(1, probe.enables);
            Assert.AreEqual(ball.entity, probe.awakeEntity, "Awake knew the entity");
            Assert.AreEqual(ball.entity, probe.enableEntity, "OnEnable knew the entity");
            Assert.Less(Vector3.Distance(probe.awakePosition, at), 2f, $"Awake saw it at {probe.awakePosition}, the shot was from {at}");
            Assert.Less(Vector3.Distance(probe.enablePosition, at), 2f);
            yield return null;
            Assert.Greater(probe.updatesWithEntity, 0);
        }

        [UnityTest]
        public IEnumerator TheBallComesHomeAndItsObjectIsUsedAgain()
        {
            var from = launcher.transform.localPosition;
            Assert.IsTrue(runner.SendCommand("Identities.Launcher_Fire", IdOf(launcher), new object[] { new Vector3(0, 0, 1) }));
            Ball ball = null;
            yield return Until(() => (ball = Object.FindAnyObjectByType<Ball>()) != null, 10, "a Ball to be made for the shot");
            var made = ball.gameObject;
            var probe = ball.GetComponent<Probe>();
            var first = ball.entity;
            Assert.Less(Vector3.Distance(ball.home, from), 0.5f, $"its home is where it was fired from: {ball.home}, the launcher stood at {from}");
            // It flies out, then comes home to where it was fired from, which its launcher has left meanwhile
            var home = ball.home;
            float far = 0, last = 0;
            yield return Until(() =>
            {
                if (!made.activeInHierarchy) return true;
                last = Vector3.Distance(made.transform.localPosition, home);
                far = Mathf.Max(far, last);
                return false;
            }, 15, "the Ball to come home and be destroyed");
            Assert.Greater(far, 1f, "it flew out before turning home");
            Assert.Less(last, 1f, "it was last seen by its home");
            // Asleep in the pool it is where its prefab has it, not where the simulation last had it: the next entity
            // it shows may have no Transform, and is then where Unity's files put it
            Assert.AreEqual(new Vector3(100, 100, 100), made.transform.localPosition, "a pooled object is back where its prefab stands");
            // The entity is gone; its object sleeps in the pool, having known its entity in OnDisable and none since
            Assert.AreEqual(1, probe.disables);
            Assert.AreEqual(0, probe.enableBuilt);
            Assert.AreEqual(1, probe.builds, "the marker survived every frame of the first flight");
            Assert.AreEqual(1, probe.disableBuilt, "OnDisable still saw the first entity's marker");
            Assert.IsTrue(probe.enabledWithList, "the fresh prefab had its initialized list");
            Assert.IsNull(ball.builds, "returning to the pool resets even initialized local references");
            Assert.IsNull(probe.mesh);
            Assert.AreEqual(first, probe.disableEntity, "OnDisable knew the entity");
            Assert.AreEqual(default(Entity), ball.entity);
            Assert.IsFalse(ball.HasComponent<Ball>());

            // The next shot's ball is the same object, awake again for another entity
            var at = launcher.transform.localPosition;
            Assert.IsTrue(runner.SendCommand("Identities.Launcher_Fire", IdOf(launcher), new object[] { new Vector3(0, 0, 1) }));
            yield return Until(() => made.activeInHierarchy, 10, "the pooled object to be used for the second shot");
            Assert.AreNotEqual(default(Entity), ball.entity);
            Assert.AreNotEqual(first, ball.entity);
            Assert.AreEqual(1, probe.awakes);
            Assert.AreEqual(2, probe.enables);
            Assert.AreEqual(ball.entity, probe.enableEntity, "OnEnable knew the new entity");
            Assert.AreEqual(0, probe.enableBuilt, "the second shot started without the first shot's marker");
            Assert.IsFalse(probe.enabledWithList, "reusing the prefab did not rerun its field initializer");
            Assert.Less(Vector3.Distance(probe.enablePosition, at), 2f, $"OnEnable saw it at {probe.enablePosition}, the shot was from {at}");
            yield return Until(() => probe.mesh != null, 10, "a second mesh at the same version");
            Assert.AreEqual(3, probe.mesh.vertexCount);
            Assert.AreEqual(1, ball.built);
            Assert.AreEqual(2, probe.builds);
            CollectionAssert.AreEqual(new[] { 2 }, ball.builds, "the view recorded only this entity's build");
        }

        // A build made while the game plays (purr run by hand) writes which GameObject shows which entity again
        // (unity.json): the runner reads it again, told by the editor's half, which looks at the file between frames,
        // so no frame of the runner's asks about a file.
        [UnityTest]
        public IEnumerator ThePrefabsAndScenesAreReadAgainWhenABuildWritesThemAgain()
        {
            var path = System.IO.Path.Combine(PurrLibrary.BuildFolder, "unity.json");
            var before = runner.map.written;
            Assert.Greater(runner.map.assets.Length, 0, "the match started with the build's prefabs and scenes");
            System.IO.File.SetLastWriteTimeUtc(path, before.AddSeconds(-90));
            var written = System.IO.File.GetLastWriteTimeUtc(path);
            Assert.AreNotEqual(before, written);
            yield return Until(() => runner.map.written == written, 10, "the runner to read unity.json again");
            Assert.Greater(runner.map.assets.Length, 0);
        }

        // The file can't always be read the moment it is found written. purr writes the map beside the file and
        // renames it over (compiler/cli/build.c, write_unity_schema), so no reader ever finds it half written; but
        // for the instant of that rename Windows gives the file to no reader, and a program that looks at what was
        // just written holds it a little longer. A read that failed was once taken for a build with no prefab and
        // no scene, as of the file's own time: nothing was stale after, nothing read it again, and the match showed
        // no prefab's object from then on (one EditMode launch in three, 2026-12-05: "Sharing violation on path",
        // then no Ball for a shot).
        //
        // Here the file is held as such a program holds it, with no other let in. The match goes on with the map it
        // had, so a prefab spawned meanwhile has its object; nothing is said while it lasts an instant, and once it
        // has lasted a second the developer is told, once; and the file is read by itself once it is let go, with
        // no build to say so.
        System.IO.FileStream mapHeld;

        [TearDown]
        public void LetTheMapGo()
        {
            mapHeld?.Dispose();
            mapHeld = null;
        }

        [UnityTest]
        public IEnumerator AMapThatCantBeReadIsKeptAsItWasAndReadOnceItCan()
        {
            var path = System.IO.Path.Combine(PurrLibrary.BuildFolder, "unity.json");
            var had = runner.map;
            Assert.Greater(had.assets.Length, 0, "the match started with the build's prefabs and scenes");
            var said = 0;
            void Heard(string message, string stack, LogType type)
            {
                if (type == LogType.Warning && message.StartsWith("Purr: can't read ", StringComparison.Ordinal) && message.Contains("unity.json")) said++;
            }
            Application.logMessageReceived += Heard;
            try
            {
                var serial = PurrRunner.MapSerial;
                System.IO.File.SetLastWriteTimeUtc(path, had.written.AddSeconds(-120));
                var written = System.IO.File.GetLastWriteTimeUtc(path);
                Assert.AreNotEqual(had.written, written);
                mapHeld = new System.IO.FileStream(path, System.IO.FileMode.Open, System.IO.FileAccess.Read, System.IO.FileShare.None);
                var heldAt = Time.realtimeSinceStartupAsDouble;
                yield return Until(() => PurrRunner.MapSerial != serial, 10, "the editor's half to find unity.json written again");
                for (var i = 0; i < 3; i++) yield return null; // A frame of the runner's asks for it, and can't have it
                Assert.Greater(runner.map.assets.Length, 0, "a map that can't be read is no build without prefabs: the match keeps the one it had");
                Assert.AreNotEqual(written, runner.map.written, "...and nothing is taken for the file as it is now");
                // (by the clock and not by these frames: on a machine that took a second over them it has been said)
                var told = said;
                if (Time.realtimeSinceStartupAsDouble - heldAt < 1) Assert.AreEqual(0, told, "a read that fails for less than a second is tried again, and nothing is said of it");

                // A prefab spawned while the file is held has its object
                launcher.GetComponent<Launcher>().Fire(new Vector3(0, 0, 1));
                yield return Until(() => Object.FindAnyObjectByType<Ball>() != null, 10, "a Ball to be made for a shot fired while unity.json is held");

                // It lasts: the developer is told what is shown meanwhile, once
                LogAssert.Expect(LogType.Warning, new System.Text.RegularExpressions.Regex(@"^Purr: can't read .*unity\.json: .+ The match keeps the last build's prefabs and scenes and tries again"));
                yield return Until(() => said > 0, 10, "the developer to be told of a map that stays unread");
                yield return Seconds(1.5f);
                Assert.AreEqual(1, said, "it is said once, however long it lasts");
                Assert.Greater(runner.map.assets.Length, 0);

                mapHeld.Dispose();
                mapHeld = null;
                yield return Until(() => runner.map.written == written, 10, "the runner to read unity.json once it is let go, with no build to tell it");
                Assert.Greater(runner.map.assets.Length, 0);
                Assert.AreNotSame(had, runner.map, "it is the file's map, read again");
            }
            finally
            {
                Application.logMessageReceived -= Heard;
            }
        }

        // What is no map, whatever time its file has: a file with nothing in it and one cut short, as a program that
        // writes the file in place leaves it between two writes. Neither is taken for the build's (so it is asked
        // for again). What purr writes for a game with no prefab and no scene is a map, with nothing in it; and where
        // there is no file there is none to ask for again until one is written.
        [UnityTest]
        public IEnumerator AMapsFileWithNoTextOrCutShortIsNoMap()
        {
            var folder = System.IO.Path.Combine(Application.temporaryCachePath, "purr-map-" + Guid.NewGuid().ToString("N"));
            System.IO.Directory.CreateDirectory(folder);
            var path = System.IO.Path.Combine(folder, "unity.json");
            try
            {
                System.IO.File.WriteAllText(path, "");
                var empty = PurrUnityMap.Load(folder);
                Assert.AreEqual(0, empty.assets.Length);
                Assert.IsTrue(empty.Stale(folder), "a file with no text is no map: it is asked for again");

                System.IO.File.WriteAllText(path, "{\"assets\": [{\"guid\": \"0123\", \"path\": \"Assets/Ba");
                var cut = PurrUnityMap.Load(folder);
                Assert.AreEqual(0, cut.assets.Length);
                Assert.IsTrue(cut.Stale(folder), "a file cut short is no map: it is asked for again");

                System.IO.File.WriteAllText(path, "{\"assets\": []}\n");
                var none = PurrUnityMap.Load(folder);
                Assert.AreEqual(0, none.assets.Length);
                Assert.IsFalse(none.Stale(folder), "what purr writes for a game with no prefab and no scene is that game's map");

                System.IO.File.WriteAllText(path, "{\"assets\": [{\"guid\": \"0123\", \"path\": \"Assets/Ball.prefab\", \"scene\": false, \"nodes\": [\"\", \"Core\"]}]}\n");
                var one = PurrUnityMap.Load(folder);
                Assert.AreEqual(1, one.assets.Length);
                Assert.AreEqual("Core", one.assets[0].nodes[1]);
                Assert.IsFalse(one.Stale(folder));

                System.IO.File.Delete(path);
                var missing = PurrUnityMap.Load(folder);
                Assert.AreEqual(0, missing.assets.Length);
                Assert.IsFalse(missing.Stale(folder), "with no file there is no map yet, and nothing to ask for again");
                System.IO.File.WriteAllText(path, "{\"assets\": []}\n");
                Assert.IsTrue(missing.Stale(folder), "...until one is written");
            }
            finally
            {
                System.IO.Directory.Delete(folder, true);
            }
            yield return null;
        }

        [UnityTest]
        public IEnumerator HasComponentIsAnsweredFromTheMatch()
        {
            var health = patient.GetComponent<Health>();
            Assert.IsTrue(health.HasComponent<Health>());
            // Purr's Transform is a component as any: an entity has one where the game's code can reach it
            Assert.IsFalse(health.HasComponent<PurrNet.Cheetah.Builtins.Transform>(), "no code of the game's reaches the Patient's Transform, and the simulation holds none");
            Assert.IsTrue(launcher.GetComponent<Mover>().HasComponent<PurrNet.Cheetah.Builtins.Transform>(), "Mover.Move writes its entity's");
            Assert.IsFalse(health.HasComponent<Launcher>());
            Assert.IsFalse(health.HasComponent<Poisoned>());
            Assert.IsTrue(launcher.GetComponent<Mover>().HasComponent<Launcher>());

            Assert.IsTrue(runner.SendCommand("Identities.Health_Poison", IdOf(patient), null));
            yield return Until(() => health.HasComponent<Poisoned>(), 10, "the Patient to be poisoned");
            Assert.IsFalse(tip.GetComponent<Health>().HasComponent<Poisoned>(), "the other Health wasn't poisoned");

            Assert.IsTrue(runner.SendCommand("Identities.Health_Cure", IdOf(patient), null));
            yield return Until(() => !health.HasComponent<Poisoned>(), 10, "the Patient to be cured");
        }

        [UnityTest]
        public IEnumerator ACommandFromCSharpTakesAList()
        {
            Assert.IsTrue(runner.SendCommand("Identities.Health_Dose", IdOf(patient), new object[] { new System.Collections.Generic.List<int> { 2, 3, 4 } }),
                "Dose(List<int>) sent");
            yield return Until(() => IntOf(patient, "Identities.Health", "dosed") == 903, 10, "the Patient's doses of 2, 3 and 4");
            // An array is a list as well, and none is an empty one
            Assert.IsTrue(runner.SendCommand("Identities.Health_Dose", IdOf(patient), new object[] { new[] { 5 } }), "Dose(int[]) sent");
            yield return Until(() => IntOf(patient, "Identities.Health", "dosed") == 501, 10, "the Patient's dose of 5");
            Assert.IsTrue(runner.SendCommand("Identities.Health_Dose", IdOf(patient), new object[] { null }), "Dose(null) sent");
            yield return Until(() => IntOf(patient, "Identities.Health", "dosed") == 0, 10, "no doses");
            // A list of another type is refused, with what it takes
            LogAssert.Expect(LogType.Error, new System.Text.RegularExpressions.Regex("`Identities.Health_Dose`'s amounts is a List<int>, but got a list of Single"));
            Assert.IsFalse(runner.SendCommand("Identities.Health_Dose", IdOf(patient), new object[] { new System.Collections.Generic.List<float> { 1 } }));
        }

        [UnityTest]
        public IEnumerator AFullCommandQueueReportsOnceAndRecovers()
        {
            var health = patient.GetComponent<Health>();
            var amounts = new System.Collections.Generic.List<int> { 0 };
            // Fill the channel before the runner has a chance to send anything, regardless of frame rate.
            for (var i = 1; i <= 4096; i++)
            {
                amounts[0] = i;
                health.Dose(amounts);
            }
            LogAssert.Expect(LogType.Error, new System.Text.RegularExpressions.Regex("Dose wasn't sent: too many commands are waiting"));
            amounts[0] = 4097;
            health.Dose(amounts);
            health.Dose(amounts);
            LogAssert.Expect(LogType.Error, new System.Text.RegularExpressions.Regex("Identities\\.Health_Dose wasn't sent: too many commands are waiting"));
            Assert.IsFalse(runner.SendCommand("Identities.Health_Dose", IdOf(patient), new object[] { amounts }));

            yield return Until(() => health.dosed == 409601, 60, "the last accepted dose to reach the patient");
            amounts[0] = 34;
            health.Dose(amounts);
            yield return Until(() => health.dosed == 3401, 10, "a fresh dose after the queue drained");
        }

        // A Session call that does nothing says why, the same words in every engine (platform/src/refusal.c)
        [UnityTest]
        public IEnumerator ASessionCallThatDoesNothingSaysWhy()
        {
            var self = runner.status.player;
            LogAssert.Expect(LogType.Warning, new System.Text.RegularExpressions.Regex($@"Session\.Kick: player {self} is this machine's own.*Session\.End"));
            LogAssert.Expect(LogType.Warning, new System.Text.RegularExpressions.Regex(@"Session\.Kick: player 999 isn't in the match"));
            Assert.IsFalse(runner.Request(PurrRequest.Kick, "out", self));
            Assert.IsFalse(runner.Request(PurrRequest.Kick, "out", 999));
            yield return null;
            yield return null; // Said with the next frame's lines
            Assert.AreEqual(PurrSessionState.Connected, runner.state, "the match goes on");
        }

        [UnityTest]
        public IEnumerator WovenCommandsCopyListsAndRespectOwnership()
        {
            var health = patient.GetComponent<Health>();
            var amounts = new System.Collections.Generic.List<int> { 2, 3, 4 };
            health.Dose(amounts);
            amounts.Clear();
            yield return Until(() => health.dosed == 903 && health.isOwner, 10, "three doses totalling nine and their sender as owner");
            health.Dose(amounts);
            yield return Until(() => health.dosed == 0, 10, "the empty list of doses");

            var more = new System.Collections.Generic.List<Portion>
            {
                new Portion { kind = DoseKind.Regular, quantity = 3 },
                new Portion { kind = DoseKind.Double, quantity = 4 }
            };
            health.Prescribe(new Portion { kind = DoseKind.Double, quantity = 2 }, more);
            more.Clear();
            yield return Until(() => health.dosed == 438 && !health.isOwner, 10, "the course in order and ownership released");

            health.Prescribe(new Portion { quantity = 7 }, more);
            health.Poison();
            yield return Until(() => health.HasComponent<Poisoned>(), 10, "the command after the rejected prescription");
            Assert.AreEqual(438, health.dosed, "the previous owner cannot prescribe again");
        }

        [UnityTest]
        public IEnumerator WithNoMatchAnIdentityShowsNoEntity()
        {
            // One the match never had: made by plain code, on no prefab the simulation spawned
            var stray = new GameObject("Stray").AddComponent<Health>();
            Assert.AreEqual(default(Entity), stray.entity);
            Assert.IsFalse(stray.HasComponent<Health>());

            var health = patient.GetComponent<Health>();
            Assert.AreNotEqual(default(Entity), health.entity);
            Object.Destroy(runner.gameObject);
            yield return null;
            yield return null;
            // The game ended: the scene's objects stay, and show none
            Assert.IsNotNull(patient);
            Assert.AreEqual(default(Entity), health.entity);
            Assert.IsFalse(health.HasComponent<Health>());
            Object.Destroy(stray.gameObject);
        }

        // What the runner's own frame costs: its Update runs before every other script's (execution order -10000),
        // so one script just before it and one just after bracket exactly it: the game's ticks for the frame, the
        // frame's packet read, and every shown entity's Transform placed.
        [UnityTest]
        public IEnumerator ARunnersFrameAllocatesNothing()
        {
            if (!Allocations.Find()) Assert.Ignore($"Unity {Application.unityVersion} counts managed allocations in none of the ways known here, so the frame's can't be measured: {Allocations.Tried}");
            var unit = Allocations.Unit;

            var start = new GameObject("Frame start").AddComponent<FrameStart>();
            var end = new GameObject("Frame end").AddComponent<FrameEnd>();
            // Balls in flight, so the frame places spawned objects too. An entity made or let go is no frame's
            // ordinary work (a GameObject is named, the pool grows), so the frames measured are ones where the three
            // balls fly: a ball lives over half a second, and a measure whose balls didn't all last is made again.
            //
            // Three balls fly once before the measured ones, for what a flight makes once and no frame makes again.
            // The frame's pass over the simulated classes keeps a copy of each class's rows, to tell a frame nothing
            // changed in (PurrIdentities.Unchanged), and the copy grows with the rows. With three balls in, the
            // Mover's rows are the scene's and theirs, and three arrays are made anew for them: the rows' values
            // (16 bytes a row), which entity each row is (4 bytes a row), and the object that shows each (a
            // reference a row). They are made in the frame the class is next compared, and a class whose rows change
            // every frame is left uncompared `Resting` frames at a time: so up to that many frames after the balls
            // came, in a frame that made no entity. They are the process's (static, by class), so a launch makes
            // them once: this test as a launch's first counted the three in its 200 frames nine launches in ten,
            // and none after any test that had flown three balls. That is an entity made, late, and not a frame's
            // ordinary work: the first flight lasts a rest and the frames that lead to one, with all three in.
            for (var flight = 0; flight < 4; flight++)
            {
                yield return Until(() => SceneObjects.All<Ball>().Length == 0, 15, "the last balls to come home");
                for (var i = 0; i < 3; i++) runner.SendCommand("Identities.Launcher_Fire", IdOf(launcher), new object[] { new Vector3(i - 1, 0, 1) });
                yield return Until(() => SceneObjects.All<Ball>().Length == 3, 10, "three balls in flight");
                for (var i = 0; i < PurrIdentities.Resting + PurrIdentities.Restless; i++) yield return null;
                if (SceneObjects.All<Ball>().Length == 3) break;
            }
            const int frames = 200;
            var measured = 0;
            long allocated = 0;
            double average = 0, worst = 0;
            var entities = 0;
            for (var attempt = 0; attempt < 8 && measured == 0; attempt++)
            {
                yield return Until(() => SceneObjects.All<Ball>().Length == 0, 15, "the last balls to come home");
                for (var i = 0; i < 3; i++) runner.SendCommand("Identities.Launcher_Fire", IdOf(launcher), new object[] { new Vector3(i - 1, 0, 1) });
                yield return Until(() => SceneObjects.All<Ball>().Length == 3, 10, "three balls in flight");
                yield return null;
                Frame.Reset();
                entities = runner.packet.EntityCount;
                for (var i = 0; i < frames; i++) yield return null;
                if (SceneObjects.All<Ball>().Length != 3 || runner.packet.EntityCount != entities) continue;
                measured = Frame.Frames;
                allocated = Frame.Allocated;
                average = Frame.Ticks * 1e6 / Stopwatch.Frequency / Math.Max(1, measured);
                worst = Frame.Worst * 1e6 / Stopwatch.Frequency;
            }
            Object.Destroy(start.gameObject);
            Object.Destroy(end.gameObject);
            Allocations.Done();
            Assert.Greater(measured, 0, $"no {frames} frames passed with three balls in flight throughout, in 8 tries");
            Debug.Log($"[measured] PurrRunner.Update, Unity {Application.unityVersion}: {average:F1} microseconds a frame on average, {worst:F1} at worst, over {measured} frames showing {entities} entities; {allocated} {unit}{Frame.Apart}");
            Assert.GreaterOrEqual(measured, frames - 2);
            Assert.AreEqual(0, allocated, $"the runner's Update made {allocated} {unit} over {measured} frames with nothing spawned or let go");
        }
    }

    // Counts the managed allocations made on this thread between Begin and End. Which way counts them differs by
    // Unity's version and runtime, so each is tried on an allocation made here, and the first that sees it is used:
    // the GC.Alloc marker through a ProfilerRecorder (what Unity 7000's Is.Not.AllocatingGCMemory counts with) or
    // through a Recorder (what Unity 6000's does), or the runtime's own count of a thread's allocated bytes, which
    // Mono hasn't.
    static class Allocations
    {
        enum Way { None, Profiler, Recorder, Bytes }

        static Way way;
        static ProfilerRecorder profiler;
#pragma warning disable CS0618 // Unity 6000.0 counts through nothing else
        static Recorder recorder;
#pragma warning restore CS0618
        static long before;
        public static byte[] kept;

        public static string Unit => way == Way.Bytes ? "bytes allocated" : "managed allocations";
        // What each way saw of the allocations made to try it, for a Unity where none counts
        public static string Tried = "";

        public static bool Find()
        {
            Tried = "";
            foreach (var tried in new[] { Way.Profiler, Way.Recorder, Way.Bytes })
            {
                Done();
                way = tried;
                var name = way == Way.Profiler ? "a ProfilerRecorder of GC.Alloc" : way == Way.Recorder ? "a Recorder of GC.Alloc" : "GC.GetAllocatedBytesForCurrentThread";
                if (way == Way.Profiler)
                {
                    profiler = new ProfilerRecorder("GC.Alloc", 1, ProfilerRecorderOptions.SumAllSamplesInFrame | ProfilerRecorderOptions.CollectOnlyOnCurrentThread);
                    if (!profiler.Valid)
                    {
                        Tried += name + " isn't valid; ";
                        continue;
                    }
                }
                if (way == Way.Recorder)
                {
#pragma warning disable CS0618
                    recorder = Recorder.Get("GC.Alloc");
#pragma warning restore CS0618
                    recorder.enabled = false;
                    recorder.FilterToCurrentThread();
                }
                // Twice, as a frame's are: a way that counts once only would see the first alone. And none where
                // none is made
                // (kept where the compiler can't see the end of them: CoreCLR makes no array nothing can reach)
                Begin();
                kept = new byte[4096];
                var first = End();
                Begin();
                kept = new byte[kept.Length];
                var second = End();
                Begin();
                var none = End();
                var least = way == Way.Bytes ? kept.Length : 1;
                if (first >= least && second >= least && none == 0) return true;
                Tried += $"{name} saw {first} and {second} of two arrays made, and {none} of nothing; ";
            }
            Done();
            return false;
        }

        public static void Begin()
        {
            if (way == Way.Profiler)
            {
                profiler.Reset();
                profiler.Start();
            }
            else if (way == Way.Recorder) recorder.enabled = true;
            else if (way == Way.Bytes) before = GC.GetAllocatedBytesForCurrentThread();
        }

        public static long End()
        {
            if (way == Way.Profiler)
            {
                profiler.Stop();
                return profiler.Count == 1 ? profiler.GetSample(0).Count : 0;
            }
            if (way == Way.Recorder)
            {
                recorder.enabled = false; // Which is when it has its count
                return recorder.sampleBlockCount;
            }
            return way == Way.Bytes ? GC.GetAllocatedBytesForCurrentThread() - before : 0;
        }

        public static void Done()
        {
            if (way == Way.Profiler) profiler.Dispose();
            if (way == Way.Recorder) recorder.enabled = false;
            way = Way.None;
        }
    }

    // What FrameStart and FrameEnd measured between them. The runner asks Unity for the joysticks' names as a game
    // starts and as the application has the focus again (PurrInputReader), and Unity makes an array of them each
    // time it is asked, having no call that makes none: what a frame that asked allocated is counted apart
    // (Asking), so Allocated is what the other frames made, and a measure says both.
    static class Frame
    {
        public static long Started, Allocated, Asking, Ticks, Worst;
        public static int Frames, Asked;
        public static int JoysticksAsked;
        public static bool Open;

        public static void Reset()
        {
            Allocated = Asking = Ticks = Worst = 0;
            Frames = Asked = 0;
            Open = false;
        }

        // What the frames that asked for the joysticks' names made, for a measure's line: nothing where none asked
        public static string Apart => Asked == 0 ? "" : $" (and {Asking} in the {Asked} of them that asked Unity for the joysticks' names)";
    }

    [DefaultExecutionOrder(-10001)]
    public class FrameStart : MonoBehaviour
    {
        void Update()
        {
            Frame.Open = true;
            Frame.JoysticksAsked = PurrInputReader.JoystickAsked;
            Allocations.Begin();
            Frame.Started = Stopwatch.GetTimestamp();
        }
    }

    [DefaultExecutionOrder(-9999)]
    public class FrameEnd : MonoBehaviour
    {
        void Update()
        {
            var ended = Stopwatch.GetTimestamp();
            var made = Allocations.End();
            if (!Frame.Open) return;
            Frame.Open = false;
            if (PurrInputReader.JoystickAsked != Frame.JoysticksAsked)
            {
                Frame.Asking += made;
                Frame.Asked++;
            }
            else
            {
                Frame.Allocated += made;
                AllocationsFound.Made(made); // Marked where the Profiler looks (PURR_ALLOCATIONS_PROFILED)
            }
            Frame.Ticks += ended - Frame.Started;
            Frame.Worst = Math.Max(Frame.Worst, ended - Frame.Started);
            Frame.Frames++;
        }
    }
}
