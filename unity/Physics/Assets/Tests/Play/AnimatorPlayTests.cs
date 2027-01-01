// The Animator scene, played in Unity (Assets/Editor/AnimatorSetup.cs makes it): the
// whole loop of the match's animator, PurrAnimator, in one project. The editor exports the fighter's controller on its
// avatar, purr bakes it into the game, the match plays it, and the scene shows its pose: a command sets the trigger
// that takes the fighter to its Jab, the Jab's clip event is heard by the game's own handler, its hand's BoxCollider
// follows the hand's bone into a ray, Walk's root motion moves a kinematic body and a plain Transform, and the bones on
// screen are the match's pose. The scene is not in Build Settings (the match starts in the Physics scene), so it is
// opened by its path, which an editor does and a player doesn't: these are an editor's tests.

#if UNITY_EDITOR
using System;
using System.Collections;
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
    public class AnimatorPlayTests
    {
        const string Scene = "Assets/Scenes/Animator.unity";

        PurrRunner runner;
        GameObject fighter, dancer;
        Boxer boxer, dancing;
        PurrAnimator anim;
        Transform hand;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            fighter = GameObject.Find("Fighter");
            dancer = GameObject.Find("Dancer");
            Assert.IsNotNull(fighter, "the Animator scene has the Fighter (Assets/Editor/AnimatorSetup.cs)");
            Assert.IsNotNull(dancer, "the Animator scene has the Dancer (Assets/Editor/AnimatorSetup.cs)");
            boxer = fighter.GetComponent<Boxer>();
            dancing = dancer.GetComponent<Boxer>();
            anim = fighter.GetComponent<PurrAnimator>();
            hand = fighter.transform.Find("Hips/Hand");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            // As Play does for a scene with simulated classes (PurrIdentities.RunnerForOpenScenes)
            Runners.Make();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(fighter) && Shown(dancer), 30, "the match to show the fighter and the dancer");
            // The state the frame shows, which the view works out from the frame the entity is first shown on
            yield return Until(() => anim.isInitialized && anim.GetCurrentAnimatorStateInfo(0).fullPathHash != 0, 10, "the fighter's PurrAnimator to read the match's animator");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
            PurrRunner.ShowsUnseen = false;
        }

        static bool Shown(GameObject item) => item.TryGetComponent<PurrEntity>(out var view) && view.showing;

        static PurrEntityId IdOf(GameObject item) => item.GetComponent<PurrEntity>().entity.id;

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

        static string At(Vector3 p) => $"({p.x:F4}, {p.y:F4}, {p.z:F4})";

        // Idle plays from the start, Speed 0: the controller's Move, its hand raised a meter a second. The hand's
        // Transform on screen is the pose the match worked out for the frame: its y the Idle's time in its loop, its x
        // and rotation the bone's rest; and the PurrAnimator reads the same state plain C# asks for
        [UnityTest]
        public IEnumerator TheBonesOnScreenAreTheMatchsPose()
        {
            Assert.IsTrue(anim.layerCount == 1 && anim.parameterCount == 2, $"the controller's layer and two parameters: {anim.layerCount} and {anim.parameterCount}");
            var rest = Quaternion.Euler(0, 0, 90);
            var seen = 0;
            var lowest = 1f;
            var highest = 0f;
            var started = Time.realtimeSinceStartup;
            while (Time.realtimeSinceStartup - started < 1.5f)
            {
                yield return null;
                var state = anim.GetCurrentAnimatorStateInfo(0);
                Assert.IsTrue(state.IsName("Move"), $"the fighter plays Move from the start (its state's hash {state.shortNameHash})");
                Assert.IsFalse(boxer.jabbing);
                var looped = state.normalizedTime - Mathf.Floor(state.normalizedTime);
                var p = hand.localPosition;
                // The pose's y is Idle's sample, which the export took 60 times a second of a straight line: the
                // frame's time in the loop, but where the loop ends and starts again between two samples
                if (looped > 0.02f && looped < 0.98f)
                {
                    Assert.AreEqual(looped, p.y, 2e-3f, $"the hand's y on screen is Idle's at its time {state.normalizedTime}: {At(p)}");
                    seen++;
                }
                Assert.AreEqual(0.5f, p.x, 1e-5f, $"the hand's x is its rest's: {At(p)}");
                Assert.AreEqual(0f, p.z, 1e-5f, $"the hand's z is its rest's: {At(p)}");
                Assert.Greater(Mathf.Abs(Quaternion.Dot(hand.localRotation, rest)), 0.99999f, $"the hand's rotation is its rest's: {hand.localRotation}");
                lowest = Mathf.Min(lowest, p.y);
                highest = Mathf.Max(highest, p.y);
            }
            Debug.Log($"[measured] animator: {seen} frames of Idle's pose checked, the hand's y from {lowest:F4} to {highest:F4}");
            Assert.Greater(seen, 10, "frames seen in Idle's loop");
            Assert.Greater(highest - lowest, 0.5f, "the hand went up and round again");
            Assert.AreEqual(Vector3.zero, fighter.transform.position, "Idle has no root motion: the fighter stays where it is");
        }

        // One that a camera sees (every one here, as a test has no screen) has its bones between the last two ticks' poses,
        // as far as the frame is: Idle's hand, which rises a meter a second, rises in frames with no new tick too
        [UnityTest]
        public IEnumerator TheBonesMoveInEveryFrame()
        {
            PurrRunner.ShowsUnseen = true;
            yield return Wait(0.2f);
            var step = 1f / Runners.TickRate;
            var (seen, between, last, tick) = (0, 0, hand.localPosition.y, 0u);
            var started = Time.realtimeSinceStartup;
            while (Time.realtimeSinceStartup - started < 1.5f)
            {
                yield return null;
                var state = anim.GetCurrentAnimatorStateInfo(0);
                var (looped, alpha, y) = (state.normalizedTime - Mathf.Floor(state.normalizedTime), runner.packet.Alpha, hand.localPosition.y);
                if (looped > step + 0.02f && looped < 0.98f)
                {
                    Assert.AreEqual(looped - step * (1 - alpha), y, 2e-3f, $"the hand's y at {alpha:F2} of the way to the tick at {looped:F4}");
                    seen++;
                    if (runner.packet.Tick == tick && y > last) between++;
                }
                (last, tick) = (y, runner.packet.Tick);
            }
            Debug.Log($"[measured] animator: {seen} frames of Idle's pose checked, {between} with no new tick in which the hand rose");
            Assert.Greater(between, 5, "frames with no new tick in which the hand rose");
            // ...and the match's own is the tick's all the while
            Assert.Less(boxer.astray, 2e-3f, $"the hand is where the tick's pose has it: {At(boxer.handAt)}");
        }

        // The class's own field of the hand's Transform, read in a [Simulate] method that says nothing of the animator: the
        // pose this tick played, not the scene's rest nor the last tick's (which would be a tick's rise, 0.03, away)
        [UnityTest]
        public IEnumerator ABonesTransformIsThisTicksPoseInSimulatedCode()
        {
            yield return Until(() => boxer.felt > 40, 10, "the fighter to have read its hand in Move");
            Debug.Log($"[measured] animator: the hand read in {boxer.felt} ticks, at most {boxer.astray:F5} from the pose of the tick");
            Assert.Less(boxer.astray, 2e-3f, $"the hand is where the tick's pose has it: {At(boxer.handAt)}");
            Assert.AreEqual(0.5f, boxer.handAt.x, 1e-4f, $"on the hips, half a meter along x: {At(boxer.handAt)}");
            Assert.AreEqual(90f, boxer.handAngles.z, 0.01f, $"turned as its rest is: {At(boxer.handAngles)}");
            Assert.AreEqual(0.5f, boxer.handInWorld.x, 1e-4f, $"in the world: {At(boxer.handInWorld)}");
        }

        // A bone code moves after the animation is moved for the match and for the screen: two meters over Idle's place, each
        // tick from where the animation has it, so it never adds up
        [UnityTest]
        public IEnumerator ABoneMovedAfterTheAnimationTakesItsHitboxAndIsShownThere()
        {
            Assert.IsTrue(runner.SendCommand("Yard.Boxer_Raise", IdOf(fighter), new object[] { 2f }));
            yield return Until(() => boxer.raised > 5, 10, "the fighter to raise its hand");
            var frames = 0;
            while (boxer.raised < 60)
            {
                yield return null;
                frames++;
                Assert.That(hand.localPosition.y, Is.InRange(1.99f, 3.01f), $"the hand on screen is two meters over Idle's: {At(hand.localPosition)}");
                Assert.That(boxer.raisedTo.y, Is.InRange(2.99f, 4.01f), $"...and in the match, the hips a meter up: {At(boxer.raisedTo)}");
            }
            Debug.Log($"[measured] animator: the hand raised in {boxer.raised} ticks, its box there in {boxer.metRaised}, {frames} frames");
            Assert.AreEqual(boxer.raised, boxer.metRaised, "ticks in which the hand's box was where the hand was put");
            Assert.AreEqual(0.5f, hand.localPosition.x, 1e-4f, "the rest of its place is the animation's");
        }

        // Punch, a command, sets the trigger: Move goes to Jab at once, the class sees its state is Jab, the Jab's event
        // at its half is heard by the game's own handler with its Float and String, the hand's BoxCollider goes out
        // with the hand's bone into the ray beside the fighter, and the Jab's exit time takes it back to Move
        [UnityTest]
        public IEnumerator APunchPlaysTheJabItsEventAndItsHitbox()
        {
            yield return Wait(0.5f);
            Assert.AreEqual(0, boxer.struck, $"the ray meets nothing while the hand is in: {At(boxer.struckAt)}");
            Assert.AreEqual(0, boxer.heard);
            Assert.IsTrue(runner.SendCommand("Yard.Boxer_Punch", IdOf(fighter), new object[0]));
            var sawJab = false;
            var handOut = 0f;
            // Until the Jab was seen and is over, and sixty frames to a second of the game's, however long each takes: a slow
            // frame would step over the hand's reach
            Time.captureDeltaTime = 1f / 60;
            try
            {
                var started = Time.realtimeSinceStartup;
                while (Time.realtimeSinceStartup - started < 20)
                {
                    yield return null;
                    if (!anim.GetCurrentAnimatorStateInfo(0).IsName("Jab"))
                    {
                        if (sawJab) break;
                        continue;
                    }
                    sawJab = true;
                    handOut = Mathf.Max(handOut, hand.localPosition.x);
                }
            }
            finally
            {
                Time.captureDeltaTime = 0;
            }
            Debug.Log($"[measured] animator: punched {boxer.punches}, {boxer.jabs} ticks of Jab, the last at {boxer.jabTime:F4}; heard {boxer.heard} " +
                      $"(radius {boxer.radius}, bone {boxer.bone}, at {boxer.heardAt:F4}); the ray met the hand {boxer.struck} ticks, at {At(boxer.struckAt)}; " +
                      $"the hand on screen out to {handOut:F4}");
            Assert.AreEqual(1, boxer.punches, "the command reached the class");
            Assert.Greater(boxer.jabs, 10, "the class saw its state was Jab (half a second, 20 ticks)");
            Assert.IsTrue(sawJab, "plain C# read the state Jab through the PurrAnimator");
            Assert.Greater(handOut, 0.9f, "the hand on screen went out with the Jab");
            Assert.AreEqual(1, boxer.heard, "the Jab's event was heard once");
            Assert.AreEqual(10, boxer.eventTick - boxer.triggerTick,
                "Jab enters at time zero on SetTrigger. Its 0.25 s event reaches Open ten 40 Hz ticks later.");
            Assert.AreEqual(0.25f, boxer.radius, "the event's Float");
            Assert.AreEqual("Hand", boxer.bone, "the event's String");
            Assert.Greater(boxer.struck, 0, "the hand's BoxCollider followed the bone out into the ray");
            Assert.AreEqual(0.9f, boxer.struckAt.x, 1e-3f, "where the ray first met the hand");
            Assert.AreEqual(1.1f, boxer.struckAt.y, 2e-3f, "on the top of the hand's box, 0.1 over the bone, the Jab's hand a meter up");
            Assert.IsFalse(boxer.jabbing, "the Jab's exit time took it back to Move");
            Assert.AreEqual(0, dancing.heard, "the dancer didn't punch");
        }

        // Walk, Speed 1, is a meter a second of root motion: the fighter's kinematic body is pushed and the dancer's
        // Transform moved, each a meter a second forward, and deltaPosition reads the tick's
        [UnityTest]
        public IEnumerator WalksRootMotionMovesTheBodyAndTheTransform()
        {
            Assert.IsTrue(runner.SendCommand("Yard.Boxer_Walk", IdOf(fighter), new object[] { 1f }));
            Assert.IsTrue(runner.SendCommand("Yard.Boxer_Walk", IdOf(dancer), new object[] { 1f }));
            yield return Until(() => fighter.transform.position.z > 0.1f && dancer.transform.position.z > 0.1f, 10, "the fighter and the dancer to walk");
            var from = fighter.transform.position;
            var dancerFrom = dancer.transform.position;
            var started = Time.realtimeSinceStartup;
            yield return Wait(1);
            var took = Time.realtimeSinceStartup - started;
            var to = fighter.transform.position;
            var dancerTo = dancer.transform.position;
            Debug.Log($"[measured] animator: in {took:F3} s the fighter walked {At(from)} to {At(to)}, the dancer {At(dancerFrom)} to {At(dancerTo)}; " +
                      $"a tick's root motion {At(boxer.moved)} and {At(dancing.moved)}; deltaPosition {At(anim.deltaPosition)}");
            Assert.AreEqual(0.025f, boxer.moved.z, 1e-3f, "a tick's root motion is a meter a second for its 0.025 seconds");
            Assert.AreEqual(0.025f, dancing.moved.z, 1e-3f, "and the dancer's");
            Assert.AreEqual(took, to.z - from.z, 0.25f, "the fighter's body walked a meter a second");
            Assert.AreEqual(took, dancerTo.z - dancerFrom.z, 0.25f, "the dancer walked a meter a second");
            Assert.AreEqual(0, to.x, 1e-4f, "straight ahead");
            Assert.AreEqual(5, dancerTo.x, 1e-4f, "straight ahead");
            Assert.AreEqual(0, to.y, 1e-4f, "the kinematic body stays up");
        }

        // Brawler, an instance of an imported model, Assets/Animator/Brawler.fbx, never unpacked: the scene adds a
        // PurrAnimator and the game's Boxer to it, the editor exports the model's objects for the bake
        // (Library/Purr/models), and its controller plays the model's own take, Step, a meter a second forward of
        // the model's root, which is root motion that moves its Transform
        [UnityTest]
        public IEnumerator AnImportedModelsInstanceWalksByItsOwnClip()
        {
            var brawler = GameObject.Find("Brawler");
            Assert.IsNotNull(brawler, "the Animator scene has the Brawler, Brawler.fbx's instance (Assets/Editor/AnimatorSetup.cs)");
            // (a playing scene's objects aren't a prefab's instances any more: the scene's file says it)
            var model = UnityEditor.AssetDatabase.AssetPathToGUID("Assets/Animator/Brawler.fbx");
            StringAssert.Contains($"m_SourcePrefab: {{fileID: 100100000, guid: {model}, type: 3}}", System.IO.File.ReadAllText(Scene), "the Brawler is still the model's instance");
            yield return Until(() => Shown(brawler), 10, "the match to show the model's instance");
            var played = brawler.GetComponent<PurrAnimator>();
            yield return Until(() => played.isInitialized && played.GetCurrentAnimatorStateInfo(0).IsName("Step"), 10, "the Brawler's PurrAnimator to play Step");
            var from = brawler.transform.position;
            var started = Time.realtimeSinceStartup;
            yield return Wait(1);
            var took = Time.realtimeSinceStartup - started;
            var to = brawler.transform.position;
            var walking = brawler.GetComponent<Boxer>();
            Debug.Log($"[measured] animator: in {took:F3} s the model's instance walked {At(from)} to {At(to)}; a tick's root motion {At(walking.moved)}");
            Assert.AreEqual(0.025f, walking.moved.z, 1e-3f, "the model's take is a meter a second of root motion");
            Assert.AreEqual(took, to.z - from.z, 0.25f, "the model's instance walked a meter a second");
            Assert.AreEqual(-5, to.x, 1e-4f, "straight ahead");
        }

        // The fighter's hand on screen is Idle's pose at the frame's time in its loop, as TheBonesOnScreenAreTheMatchsPose
        // checks; false where the loop ends and starts again between two of the export's samples
        bool FightersHandIsIdles()
        {
            var state = anim.GetCurrentAnimatorStateInfo(0);
            var looped = state.normalizedTime - Mathf.Floor(state.normalizedTime);
            var p = hand.localPosition;
            Assert.AreEqual(0.5f, p.x, 1e-5f, $"the fighter's hand's x is its rest's: {At(p)}");
            Assert.Greater(Mathf.Abs(Quaternion.Dot(hand.localRotation, Quaternion.Euler(0, 0, 90))), 0.99999f, $"the fighter's hand's rotation is its rest's: {hand.localRotation}");
            if (looped <= 0.02f || looped >= 0.98f) return false;
            Assert.AreEqual(looped, p.y, 2e-3f, $"the fighter's hand's y on screen is Idle's at its time {state.normalizedTime}: {At(p)}");
            return true;
        }

        // The Planter's [View] plants its foot, this machine's own IK: the foot on screen is at the goal the very frame
        // the view first sets it, and back at its rest the frame it stops; the match never has it, so a recording made
        // while it planted replays with every tick's world hash the same, the view's goals none of it
        [UnityTest]
        public IEnumerator AViewsIKPlantsTheFootTheSameFrameAndNotTheMatch()
        {
            var leg = GameObject.Find("Planter");
            Assert.IsNotNull(leg, "the Animator scene has the Planter (Assets/Editor/AnimatorSetup.cs)");
            var planter = leg.GetComponent<Planter>();
            var foot = leg.transform.Find("Hips/Thigh/Shin/Foot");
            yield return Until(() => Shown(leg) && leg.GetComponent<PurrAnimator>().isInitialized, 10, "the match to show the Planter");
            yield return null;
            var rest = foot.position;
            Assert.AreEqual(new Vector3(0.1f, 0.1f, 5).ToString("F4"), rest.ToString("F4"), "the foot is at its rest before any goal");
            var goal = new Vector3(0.1f, 0.3f, 5.2f);
            planter.goal = goal;
            planter.planting = true;
            // The next frame writes them into the game, and its view reads them: the foot is at the goal that frame
            yield return null;
            Assert.IsTrue(planter.planting, "the view read the goal this frame");
            Assert.Less(Vector3.Distance(foot.position, goal), 1e-3f, $"the foot is planted at {At(goal)} the frame the view set it: {At(foot.position)}");
            var frames = 0;
            var idle = 0;
            var started = Time.realtimeSinceStartup;
            while (Time.realtimeSinceStartup - started < 0.5f)
            {
                yield return null;
                frames++;
                Assert.Less(Vector3.Distance(foot.position, goal), 1e-3f, $"the foot stays planted, each frame the view sets it: {At(foot.position)}");
                // The fighter, which aims at nothing, keeps the match's pose while the late pass poses the leg
                if (FightersHandIsIdles()) idle++;
            }
            Assert.Greater(idle, 5, "frames the fighter's hand was Idle's pose while the leg planted");
            planter.planting = false;
            yield return null;
            Assert.Less(Vector3.Distance(foot.position, rest), 1e-4f, $"the frame the view sets none, the foot is at its rest: {At(foot.position)}");
            Debug.Log($"[measured] animator: a [View]'s IK planted the foot {frames} frames, each the frame it was set");
            // What the match played meanwhile, made again with no view planting: every tick's world as recorded
            Assert.IsTrue(runner.Pause(), $"the match pauses: {runner.travel.state}");
            var recording = runner.Recording();
            Assert.IsNotNull(recording, "the match was recorded from its start");
            Assert.IsTrue(runner.Replay(recording), "the recording replays");
            var last = runner.travel.last;
            Assert.IsTrue(runner.ShowTick(last), $"the replay shows its last tick, {last}");
            var travel = runner.travel;
            Debug.Log($"[measured] animator: the recording replayed to tick {travel.checkedTo} of {travel.first}..{travel.last}, the first differing {travel.differs}");
            Assert.AreEqual(0, travel.otherBuild, "the recording is this build's");
            Assert.AreEqual(0u, travel.unreadable, "every tick replayed");
            Assert.AreEqual(0u, travel.differs, $"no tick's world hash differs from the recording's (expected {travel.expected:X16}, got {travel.got:X16})");
            Assert.GreaterOrEqual(travel.checkedTo, last, "every tick was checked");
            runner.EndReplay();
        }

        // The Gazer's [View] has its head look, a humanoid's (PurrAnimator.SetLookAtPosition and SetLookAtWeight, as
        // Unity's): the head on screen faces the target the frame the view sets it, every other bone keeps its pose (the
        // body's weight is 0), the leg, which aims at nothing, stays at its rest, and the frame it stops, the head is back
        [UnityTest]
        public IEnumerator AViewsLookTurnsTheHeadAndNoOtherBone()
        {
            var body = GameObject.Find("Gazer");
            Assert.IsNotNull(body, "the Animator scene has the Gazer (Assets/Editor/AnimatorSetup.cs)");
            var gazer = body.GetComponent<Gazer>();
            var foot = GameObject.Find("Planter").transform.Find("Hips/Thigh/Shin/Foot");
            yield return Until(() => Shown(body) && body.GetComponent<PurrAnimator>().isInitialized, 10, "the match to show the Gazer");
            yield return null;
            var bones = body.GetComponentsInChildren<Transform>();
            var head = body.transform.Find("Hips/Spine/Chest/Neck/Head");
            var rest = new Quaternion[bones.Length];
            for (var i = 0; i < bones.Length; i++) rest[i] = bones[i].rotation;
            var headRest = head.rotation;
            var footRest = foot.position;
            Assert.Greater(Mathf.Abs(Quaternion.Dot(headRest, Quaternion.identity)), 0.99999f, $"the head is at its rest, no turn, before any look: {headRest}");
            // 45 degrees to its left and level
            var target = head.position + new Vector3(-1, 0, 1);
            gazer.target = target;
            gazer.looking = true;
            var frames = 0;
            var started = Time.realtimeSinceStartup;
            while (Time.realtimeSinceStartup - started < 0.5f)
            {
                yield return null;
                frames++;
                var facing = head.rotation * Vector3.forward;
                var way = (target - head.position).normalized;
                Assert.Less(Vector3.Angle(facing, way), 0.1f, $"the head faces {At(target)} the frame the view sets it: it faces {At(facing)}, the way is {At(way)}");
                for (var i = 0; i < bones.Length; i++)
                    if (bones[i] != head)
                        Assert.Greater(Mathf.Abs(Quaternion.Dot(bones[i].rotation, rest[i])), 0.99999f, $"{bones[i].name} keeps its pose while the head looks: {bones[i].rotation}, at rest {rest[i]}");
                Assert.Less(Vector3.Distance(foot.position, footRest), 1e-4f, $"the leg, which aims at nothing, stays at its rest: {At(foot.position)}");
            }
            gazer.looking = false;
            yield return null;
            Assert.Greater(Mathf.Abs(Quaternion.Dot(head.rotation, headRest)), 0.99999f, $"the frame the view sets no look, the head is at its rest: {head.rotation}");
            Debug.Log($"[measured] animator: a [View]'s look turned the head {frames} frames, each the frame it was set");
        }

        // The Hooker's hand is a Convex MeshCollider, a cube 0.2 across, on the hand's bone: the match moves its hull with
        // the bone (FollowBonesHull), so a ray down onto where the hand is meets the hull's top, 0.1 over the bone, at
        // the height Idle raises the hand to that tick, and a ray 0.3 m beside it meets nothing
        [UnityTest]
        public IEnumerator AConvexMeshColliderOnABoneFollowsIt()
        {
            var item = GameObject.Find("Hooker");
            Assert.IsNotNull(item, "the Animator scene has the Hooker (Assets/Editor/AnimatorSetup.cs)");
            var hooker = item.GetComponent<Hooker>();
            // A frame shows a simulated field between two ticks' values: from the third tick the ray met the hull, both
            // of a frame's ticks have its height
            yield return Until(() => Shown(item) && hooker.met > 2, 10, "the Hooker's ray to meet its hand");
            var checkedTicks = 0;
            var lowest = 10f;
            var highest = 0f;
            var started = Time.realtimeSinceStartup;
            while (Time.realtimeSinceStartup - started < 1.5f)
            {
                yield return null;
                var looped = hooker.time - Mathf.Floor(hooker.time);
                lowest = Mathf.Min(lowest, hooker.top);
                highest = Mathf.Max(highest, hooker.top);
                // Idle keeps the hand from a meter to two meters up, so the hull's top from 1.1 to 2.1, every tick
                Assert.That(hooker.top, Is.InRange(1.1f - 0.03f, 2.1f + 0.03f), $"the ray meets the hand's hull where Idle has the hand, Idle at {hooker.time}, the ray met {hooker.met} ticks");
                if (looped < 0.05f || looped > 0.95f) continue;
                // The hull's top, 0.1 over the hand's bone a meter up and Idle's time over that; within a tick of Idle's
                // raise (0.025 m), the tick the ray looks at against the tick its pose moved the hull
                Assert.AreEqual(1.1f + looped, hooker.top, 0.03f, $"the ray meets the hand's hull where the bone is, Idle at {hooker.time}");
                checkedTicks++;
            }
            Debug.Log($"[measured] animator: the hand's hull met {hooker.met} ticks, from {lowest:F4} to {highest:F4} high; {checkedTicks} frames checked; beside it {hooker.beside}");
            Assert.Greater(checkedTicks, 10, "frames the hull was checked against Idle's raise");
            Assert.Greater(highest - lowest, 0.5f, "the hull went up with the hand");
            Assert.AreEqual(0, hooker.beside, "a ray 0.3 m beside the hand meets nothing");
        }
    }
}
#endif
