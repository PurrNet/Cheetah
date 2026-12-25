// The Controller scene, played in Unity (Assets/Editor/ControllerSetup.cs makes it):
// Unity's CharacterController in simulated code, on Box3D's mover, walked by the Walker of Unity's tutorials, unchanged
// but for its base class, with the test's W held, beside the same lanes with Unity's own CharacterController, PhysX's,
// walked by the same lines (UnityWalker). The scene is not in Build Settings (the match starts in the Physics scene), so
// it is opened by its path, which an editor does and a player doesn't: these are an editor's tests.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Yard.Tests
{
    public class ControllerTests
    {
        const string Scene = "Assets/Scenes/Controller.unity";
        static readonly string[] Lanes = { "Floor", "Gentle", "Steep", "Step", "Ledge" };

        // Where PhysX's walker came to rest on each lane, its feet's y and z (UnityWalker, measured once on 6000.0.85f2;
        // each run says it again in its [measured] lines), with how far along z the simulation's may be from it. The
        // walls' faces are at z 8, and each walker rests the radius and the skin from what it touches (0.5 and 0.08)
        static readonly (float y, float z, float within, string where)[] PhysX =
        {
            (0.08f, 7.42f, 0.002f, "at the wall, on the floor"),
            (1.58f, 7.42f, 0.002f, "up the slope of 30 degrees, on its ledge 1.5 high, at the wall"),
            // The simulation stops 3.6 cm short of PhysX, its capsule the skin from the slope's face as from a wall
            // (unity/dev.purrnet.cheetah/Documentation~/physics.md, "Where it behaves differently from Unity")
            (0.08f, 2.70f, 0.04f, "at the foot of the slope of 60 degrees, which it doesn't climb"),
            (0.33f, 7.42f, 0.002f, "up the step 0.25 high, at the wall"),
            (0.08f, 7.42f, 0.002f, "off the ledge 2 high, on the floor at the wall"),
        };

        // Where along z PhysX's walker landed off the ledge, and the simulation's within a tick's walk of it (6 m/s for
        // 0.025 s): it lands a tick later
        const float PhysXLanded = 5.25f, LandedWithin = 0.15f + 0.002f;

        PurrRunner runner;
        GameObject[] walkers, twins;
        Footing[] footings;
        UnityWalker[] unity;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            walkers = Lanes.Select(l => GameObject.Find(l + "Walker")).ToArray();
            twins = Lanes.Select(l => GameObject.Find("Unity" + l + "Walker")).ToArray();
            Assert.IsTrue(walkers.All(w => w != null) && twins.All(t => t != null), "the Controller scene has its walkers (Assets/Editor/ControllerSetup.cs)");
            footings = walkers.Select(w => w.GetComponent<Footing>()).ToArray();
            unity = twins.Select(t => t.GetComponent<UnityWalker>()).ToArray();
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            UnityWalker.forward = 0;
            // As Play does for a scene with simulated classes (PurrIdentities.RunnerForOpenScenes)
            Runners.Make();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => walkers.All(Shown), 30, "the match to show the walkers");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            UnityWalker.forward = 0;
            if (runner != null)
            {
                runner.editInput -= Hold;
                Object.Destroy(runner.gameObject);
            }
            yield return null;
        }

        static bool Shown(GameObject item) => item.TryGetComponent<PurrEntity>(out var view) && view.showing;

        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        static IEnumerator Wait(float seconds)
        {
            var started = Time.realtimeSinceStartup;
            while (Time.realtimeSinceStartup - started < seconds) yield return null;
        }

        // The keyboard: W held, which the Walker reads as Input.GetAxis("Vertical")
        static void Hold(ref PurrEmbedInput input)
        {
            Assert.IsTrue(input.Hold("w"), "Purr's keyboard has w");
        }

        static string At(Vector3 p) => $"({p.x:F4}, {p.y:F4}, {p.z:F4})";

        // Each walker stands, then walks along z with W held until it comes to rest: the floor's at its wall, the gentle
        // slope's up its slope at its wall, the steep one's at the foot of its slope, the step's up its step at its wall,
        // and the ledge's off its ledge onto the floor and on to its wall, grounded; each where PhysX's walker is
        [UnityTest]
        public IEnumerator TheWalkerWalksWherePhysXWalksIt()
        {
            yield return Until(() => footings.All(f => f.grounded) && unity.All(u => u.grounded), 20, "every walker to stand on the ground");
            for (var i = 0; i < Lanes.Length; i++)
            {
                Debug.Log($"[measured] controller {Lanes[i]}, standing: simulation {At(walkers[i].transform.position)}, PhysX {At(twins[i].transform.localPosition)}");
            }
            runner.editInput += Hold;
            UnityWalker.forward = 1;
            // The longest walk is 8 meters at 6 a second, and the ledge's fall half a second
            yield return Wait(4);
            var walked = walkers.Select(w => w.transform.position).ToArray();
            var twinWalked = twins.Select(t => t.transform.localPosition).ToArray();
            yield return Wait(0.5f);
            var failures = new System.Collections.Generic.List<string>();
            for (var i = 0; i < Lanes.Length; i++)
            {
                var ours = walkers[i].transform.position;
                var theirs = twins[i].transform.localPosition;
                ours.x -= 4 * i;
                theirs.x -= 4 * i;
                Debug.Log($"[measured] controller {Lanes[i]}: simulation {At(ours)}{(footings[i].grounded ? " grounded" : "")}, " +
                          $"{footings[i].landings} landings, the last at z {footings[i].landedAt:F4}, moved {Vector3.Distance(walked[i], walkers[i].transform.position):F4} in the last half second; " +
                          $"PhysX {At(theirs)}{(unity[i].grounded ? " grounded" : "")}, {unity[i].landings} landings, the last at z {unity[i].landedAt:F4}, " +
                          $"moved {Vector3.Distance(twinWalked[i], twins[i].transform.localPosition):F4}");
                var physx = PhysX[i];
                if (Mathf.Abs(ours.x) > 0.002f || Mathf.Abs(ours.y - physx.y) > 0.002f || Mathf.Abs(ours.z - physx.z) > physx.within)
                    failures.Add($"{Lanes[i]}: the simulation's walker is at {At(ours)}, and PhysX's came to rest {physx.where} at (0, {physx.y}, {physx.z}), within {physx.within} along z");
                if (!footings[i].grounded) failures.Add($"{Lanes[i]}: the simulation's walker isn't grounded {physx.where}, and PhysX's is");
                // Each stands from the start, and the ledge's lands once more off it, as PhysX's
                if (footings[i].landings != (i == 4 ? 2 : 1)) failures.Add($"{Lanes[i]}: the simulation's walker came to the ground {footings[i].landings} times, PhysX's {(i == 4 ? 2 : 1)}");
            }
            if (Mathf.Abs(footings[4].landedAt - PhysXLanded) > LandedWithin)
                failures.Add($"Ledge: the simulation's walker landed at z {footings[4].landedAt}, PhysX's at {PhysXLanded}, within {LandedWithin}");
            Assert.IsEmpty(failures, string.Join("\n", failures));
        }

        // The mirror Off, as the runner has it unless it's set: a walker's CharacterController is the match's mover, and
        // off for Unity's physics; the lanes it walks, with no body, are scenery and on; and the twins' controllers, which
        // UnityOnlyPhysics keeps Unity's, are as they were
        [UnityTest]
        public IEnumerator TheMirrorOffTurnsASimulatedControllerOff()
        {
            Assert.AreEqual(PhysicsMirror.Off, runner.physicsMirror, "the runner's mirror is Off unless it's set");
            Assert.IsTrue(walkers.All(w => !w.GetComponent<CharacterController>().enabled), "each simulated walker's controller is off for Unity's physics");
            Assert.IsTrue(twins.All(t => t.GetComponent<CharacterController>().enabled), "Unity's own walkers' are Unity's");
            Assert.IsTrue(GameObject.Find("Floor").GetComponent<BoxCollider>().enabled, "the floor is scenery, the match's and Unity's both");
            yield return Until(() => footings.All(f => f.grounded), 20, "every simulated walker to stand on the ground, which the match's mover finds");
        }

        // Plain C# reads the match's controller through its PurrCharacterController, each frame as the match's code read it:
        // in the air, on the floor, at the wall, and each setting, size and switch that code changed, in the object's own
        // size. What it writes is left undone and said; and with no match it reads the Inspector's
        [UnityTest]
        public IEnumerator PlainCSharpReadsTheMatchsController()
        {
            var pacer = GameObject.Find("Pacer").GetComponent<Pacer>();
            var controller = pacer.GetComponent<PurrCharacterController>();
            yield return Until(() => Shown(pacer.gameObject) && pacer.steps > 0, 30, "the match to show the Pacer");
            Assert.AreEqual(2f, controller.height, 1e-5f, "its height is the object's, whose size is 2");
            Assert.AreEqual(0.5f, controller.radius, 1e-5f);
            Assert.AreEqual(new Vector3(0, 1, 0), controller.center);
            Assert.AreEqual((45f, 0.3f, 0.08f, 0.001f, true, true),
                (controller.slopeLimit, controller.stepOffset, controller.skinWidth, controller.minMoveDistance, controller.detectCollisions, controller.enabled));
            int fell = 0, stood = 0, met = 0, each = 0;
            Paces.onEach = shown => each += shown == controller ? 1 : 0;
            var started = Time.realtimeSinceStartup;
            while (pacer.steps < Pacer.TurnsOff + 20)
            {
                Assert.Less(Time.realtimeSinceStartup - started, 30, "the Pacer's walk ends");
                var when = $"at step {pacer.steps}";
                Assert.AreEqual(pacer.grounded, controller.isGrounded, when);
                Assert.AreEqual((CollisionFlags)pacer.touched, controller.collisionFlags, when);
                Assert.AreEqual(pacer.velocity, controller.velocity, when);
                if (!controller.isGrounded) fell++;
                else if (controller.collisionFlags == CollisionFlags.Below) stood++;
                if ((controller.collisionFlags & CollisionFlags.Sides) != 0) met++;
                yield return null;
            }
            Assert.IsTrue(fell > 0 && stood > 0 && met > 0, $"it fell in {fell} frames, walked in {stood} and was at the wall in {met}");
            Paces.onEach = null;
            Assert.Greater(each, 0, "a static [View] of a PurrCharacterController alone runs for the Pacer's");
            Assert.Greater(pacer.seen, 0, "the Pacer's [View] is handed its object's controller");
            Assert.AreEqual((CollisionFlags)pacer.touched, pacer.hit, "...and reads the match's by it");
            Assert.IsTrue(pacer.kept, "...which is the one its field has, that only the simulation's code gives it");
            Assert.AreEqual((30f, 0.1f, 0.05f, 0.002f, false, false),
                (controller.slopeLimit, controller.stepOffset, controller.skinWidth, controller.minMoveDistance, controller.detectCollisions, controller.enabled));
            Assert.AreEqual(1f, controller.height, 1e-5f, "half of what it was, as the code set it");
            Assert.AreEqual(0.25f, controller.radius, 1e-5f);
            Assert.AreEqual(new Vector3(0, 0.5f, 0), controller.center);

            LogAssert.Expect(LogType.Error, new Regex("^Plain C# can't set enabled on Pacer's PurrCharacterController"));
            LogAssert.Expect(LogType.Error, new Regex("^Plain C# can't call Move on Pacer's PurrCharacterController"));
            controller.enabled = true;
            controller.Move(Vector3.up);
            Assert.IsFalse(controller.enabled, "the match switches it");

            Object.Destroy(runner.gameObject);
            yield return null;
            yield return null;
            Assert.AreEqual((45f, 2f, 0.5f, true, true, false),
                (controller.slopeLimit, controller.height, controller.radius, controller.detectCollisions, controller.enabled, controller.isGrounded), "the Inspector's, with no match");
        }

        // Unity's own CharacterController set where it isn't by its transform, as `transform.position = spawn;` does: what
        // its next Move starts from, with Physics.autoSyncTransforms off (Unity's default), after Physics.SyncTransforms(),
        // with the controller off while it's set, and with autoSyncTransforms on (the runner's while a game runs). As
        // measured on 6000.0.85f2: from where PhysX had it with the transforms not synced, from where it was set
        // otherwise. The simulation's Move starts from the Transform, so from where it was set, always
        [UnityTest]
        public IEnumerator ATeleportedControllerMovesFromWhereUnityHasIt()
        {
#pragma warning disable CS0618 // Deprecated from 6000.6 on, and still what it was: the setting is what is measured
            var synced = Physics.autoSyncTransforms;
            var mover = new GameObject("Teleported");
            try
            {
                mover.transform.position = new Vector3(-100, 50, 0);
                var controller = mover.AddComponent<CharacterController>();
                var spawn = new Vector3(-100, 50, 10);
                foreach (var way in new[] { "off", "synced", "disabled", "auto" })
                {
                    Physics.autoSyncTransforms = way == "auto";
                    controller.Move(new Vector3(0, 0, 0.01f));
                    yield return null;
                    var before = mover.transform.position;
                    if (way == "disabled") controller.enabled = false;
                    mover.transform.position = spawn;
                    if (way == "disabled") controller.enabled = true;
                    if (way == "synced") Physics.SyncTransforms();
                    controller.Move(new Vector3(0.5f, 0, 0));
                    var after = mover.transform.position;
                    var fromSet = Vector3.Distance(after, spawn + new Vector3(0.5f, 0, 0)) < 1e-3f;
                    Debug.Log($"[measured] controller teleported, {way}: from {At(before)} set to {At(spawn)}, then Move (0.5, 0, 0) ends at {At(after)}" +
                              $" ({(fromSet ? "from where it was set" : "not from where it was set")})");
                    Assert.AreEqual(way != "off", fromSet, $"with {way}, Unity's Move starts from where it was {(way == "off" ? "before" : "set")}, as measured");
                    if (way == "off") Assert.Less(Vector3.Distance(after, before + new Vector3(0.5f, 0, 0)), 1e-3f, "...from where PhysX had it");
                    mover.transform.position = new Vector3(-100, 50, 0);
                    Physics.SyncTransforms();
                }
            }
            finally
            {
                Physics.autoSyncTransforms = synced;
                Object.Destroy(mover);
            }
#pragma warning restore CS0618
        }
    }
}
#endif
