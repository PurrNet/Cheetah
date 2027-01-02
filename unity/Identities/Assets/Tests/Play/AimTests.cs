// The Aim scene, played in Unity (Assets/Game/Aimer.cs; the scene is Unity's own bytes, made by
// Assets/Editor/AimSetup.cs). `Camera.main.ScreenPointToRay(Input.mousePosition)` in a [Simulate] method is worked
// out by Unity's camera on the player's machine every frame, sent as the player's input and read by the simulation:
// nothing was added to the scene for it, and the sampler hooks itself
// up as the game loads. The test is the mouse: it says where the pointer is through the runner's EditInput, as a bot
// or a replay would, and checks the ray the simulation read against the one the scene's camera casts through that
// place. Nobody owns the Aimer, so the ray is the host's: here the only player's. A finger is put on the screen the
// same way, as the runner's touch events, and the ray through it is the camera's too (`Input.GetTouch(0).position`).
// The scene is not in Build Settings (the game starts in the Arena), so it is opened by its path, which an editor
// does and a player doesn't: these are an editor's tests.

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
using Object = UnityEngine.Object;

namespace Identities.Tests
{
    public class AimTests
    {
        const string Scene = "Assets/Scenes/Aim.unity";

        PurrRunner runner;
        Aimer aimer;
        Camera eye;
        Vector2 pointed; // Where the test points, in Unity's screen places: pixels from the bottom left
        readonly List<PurrEmbedTouch> fingers = new List<PurrEmbedTouch>(); // The next frame's touch events

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            aimer = Object.FindAnyObjectByType<Aimer>();
            Assert.IsNotNull(aimer, "the Aim scene has an Aimer");
            eye = Camera.main;
            Assert.IsNotNull(eye, "the Aim scene's camera is tagged MainCamera");
            Assert.That(Screen.width > 0 && Screen.height > 0, $"a screen to point at ({Screen.width} by {Screen.height})");
            pointed = new Vector2(Screen.width * 0.5f, Screen.height * 0.5f);
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            OwnRunners.Play();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            runner.editInput += Point;
            yield return Until(() => Shown(aimer.gameObject) && aimer.ticks > 0, 30, "the match to show the Aimer and tick it");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null)
            {
                runner.editInput -= Point;
                Object.Destroy(runner.gameObject);
            }
            yield return null;
        }

        // The mouse is where the test points, and the fingers do what the test said since the last frame: the devices'
        // places are from the top left
        unsafe void Point(ref PurrEmbedInput input)
        {
            input.mouseX = pointed.x;
            input.mouseY = Screen.height - pointed.y;
            fixed (byte* bytes = input.touches)
            {
                foreach (var touch in fingers)
                {
                    if (input.touchCount >= PurrEmbedInput.TouchMax) break;
                    ((PurrEmbedTouch*)bytes)[input.touchCount++] = touch;
                }
            }
            fingers.Clear();
        }

        // A finger touches (0), moves (1) or lifts (2) at `at`, in Unity's screen places
        void Finger(uint phase, Vector2 at)
        {
            fingers.Add(new PurrEmbedTouch { phase = phase, source = 1, x = at.x, y = Screen.height - at.y });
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

        // ...and says, when it gives up, what `what` says then
        static IEnumerator Until(Func<bool> done, float seconds, Func<string> what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what()}");
                yield return null;
            }
        }

        // Points at `at`, and waits for the Aimer to aim along the ray the scene's camera casts through it, and its
        // object to face that way
        IEnumerator Aimed(Vector2 at, string where)
        {
            pointed = at;
            var wanted = eye.ScreenPointToRay(new Vector3(at.x, at.y, 0f)).direction;
            yield return Until(() => (aimer.aim - wanted).magnitude < 1e-4f, 30,
                $"the Aimer to aim along {wanted:F4}, the camera's ray through {where}; it aims along {aimer.aim:F4}");
            yield return Until(() => (aimer.transform.rotation * Vector3.forward - wanted).magnitude < 1e-3f, 30,
                $"the Aimer's object to face {wanted:F4}; it faces {aimer.transform.rotation * Vector3.forward:F4}");
        }

        [UnityTest]
        public IEnumerator TheRayIsTheCamerasThroughWhereThePlayerPoints()
        {
            // The middle of the screen: the camera's own forward, 45 degrees down
            yield return Aimed(new Vector2(Screen.width * 0.5f, Screen.height * 0.5f), "the middle");
            Assert.That((aimer.aim - eye.transform.forward).magnitude, Is.LessThan(1e-4f), "through the middle is the camera's forward");
            // A quarter across and three quarters up: left of the middle and less steep
            yield return Aimed(new Vector2(Screen.width * 0.25f, Screen.height * 0.75f), "a quarter across and three quarters up");
            Assert.Less(aimer.aim.x, 0f, "left of the middle");
            Assert.Greater(aimer.aim.y, eye.transform.forward.y, "less steep than the middle");
            // The bottom right corner
            yield return Aimed(new Vector2(Screen.width - 1, 0), "the bottom right corner");
            Assert.Greater(aimer.aim.x, 0f);
        }

        // The camera's own Transform: where it is and how it's turned, whichever way it's turned, though only its angles are sent
        [UnityTest]
        public IEnumerator TheCamerasTransformIsTheOnesTheSimulationReads()
        {
            foreach (var turn in new[] { new Vector3(45f, 0f, 0f), new Vector3(-20f, 130f, 0f), new Vector3(10f, 250f, 35f), new Vector3(90f, 30f, 0f) })
            {
                eye.transform.SetPositionAndRotation(new Vector3(turn.y, 5f, -turn.x), Quaternion.Euler(turn));
                var at = eye.transform;
                yield return Until(() => (aimer.eye - at.position).magnitude < 1e-4f && (aimer.ahead - at.forward).magnitude < 1e-4f
                        && (aimer.over - at.up).magnitude < 1e-4f && Quaternion.Angle(aimer.turn, at.rotation) < 0.1f && Mathf.Abs(Mathf.DeltaAngle(aimer.yaw, at.eulerAngles.y)) < 0.01f, 30,
                    () => $"the simulation to read the camera at {at.position}, turned {at.eulerAngles:F4}; it reads {aimer.eye}, forward {aimer.ahead:F4} of {at.forward:F4}, up {aimer.over:F4} of {at.up:F4}, yaw {aimer.yaw}");
            }
        }

        // A plain script's input (PurrRunner.SetInput): the last one set in every tick, beside what the camera's input
        // sends; a bool set for one frame in a tick, though frames come faster than ticks; kept while the game is off and
        // given to the one that starts; and another struct refused, saying which the game's is
        [UnityTest]
        public IEnumerator TheInputAScriptSetsIsWhatTheSimulationReads()
        {
            Assert.IsTrue(runner.SetInput(new Stick { yaw = 725.5f, lean = new Vector2(-0.25f, 1f), grip = Grip.Firm }));
            yield return Until(() => aimer.stickYaw == 725.5f && aimer.lean == new Vector2(-0.25f, 1f) && aimer.grip == Grip.Firm, 30,
                () => $"the simulation to read the input set; it reads {aimer.stickYaw}, {aimer.lean}, {aimer.grip}");
            Assert.AreEqual(0, aimer.fired);
            var ticks = aimer.ticks;
            yield return Until(() => aimer.ticks > ticks + 5, 30, "more ticks");
            Assert.AreEqual(725.5f, aimer.stickYaw, "set once, it's every tick's");
            yield return Aimed(new Vector2(Screen.width * 0.25f, Screen.height * 0.75f), "a quarter across, with the input set");

            runner.SetInput(new Stick { yaw = 1f, fire = true });
            yield return null;
            runner.SetInput(new Stick { yaw = 2f });
            yield return Until(() => aimer.stickYaw == 2f, 30, "the next input");
            Assert.GreaterOrEqual(aimer.fired, 1, "a bool set for one frame is in a tick");
            var fired = aimer.fired;
            ticks = aimer.ticks;
            yield return Until(() => aimer.ticks > ticks + 5, 30, "more ticks");
            Assert.AreEqual(fired, aimer.fired, "and no longer");

            LogAssert.Expect(LogType.Error, new System.Text.RegularExpressions.Regex("SetInput<Vector3>.*Vector3"));
            Assert.IsFalse(runner.SetInput(Vector3.up));
            Assert.IsFalse(runner.SetInput(Vector3.up), "said once");

            runner.enabled = false;
            yield return null;
            Assert.IsTrue(runner.SetInput(new Stick { yaw = 33f }), "kept for the game that starts");
            runner.enabled = true;
            PurrNet.Cheetah.Session.Start(); // Turned on again, a runner with no start flag starts nothing itself
            yield return Until(() => aimer.stickYaw == 33f, 30, () => $"the game that starts to have the input set before it; it reads {aimer.stickYaw}");
        }

        // [Accumulate]: what each frame gives is in one tick, however many frames or ticks come between, and what a script
        // set before the match is in none
        [UnityTest]
        public IEnumerator WhatAccumulatesIsInOneTick()
        {
            var ticks = aimer.ticks;
            for (var i = 0; i < 40; i++)
            {
                Assert.IsTrue(runner.SetInput(new Stick { yaw = i, kick = new Vector2(1f, -0.5f), tap = i == 20 }));
                yield return null;
            }
            yield return Until(() => aimer.stickYaw == 39f && aimer.ticks > ticks + 10, 30, "the last one set, and more ticks");
            Assert.AreEqual(new Vector2(40f, -20f), aimer.kicked, "each frame's is in one tick");
            Assert.AreEqual(1, aimer.tapped, "a tap is in one tick");
            // Two in a frame are both in it
            runner.SetInput(new Stick { yaw = 50f, kick = Vector2.up });
            runner.SetInput(new Stick { yaw = 51f, kick = Vector2.up });
            yield return Until(() => aimer.stickYaw == 51f, 30, "the next one set");
            Assert.AreEqual(new Vector2(40f, -18f), aimer.kicked);

            runner.enabled = false;
            yield return null;
            Assert.IsTrue(runner.SetInput(new Stick { yaw = 7f, kick = Vector2.one, tap = true }));
            runner.enabled = true;
            PurrNet.Cheetah.Session.Start(); // Turned on again, a runner with no start flag starts nothing itself
            yield return Until(() => aimer.stickYaw == 7f, 30, "the game that starts to have the input set before it");
            Assert.AreEqual(Vector2.zero, aimer.kicked, "what moved before the match is in none of its ticks");
            Assert.AreEqual(0, aimer.tapped);
        }

        // A game's other input: each is set on its own, and the other stays as it was, also over the match's start
        [UnityTest]
        public IEnumerator EachOfSeveralInputsIsSetOnItsOwn()
        {
            Assert.IsTrue(runner.SetInput(new Stick { yaw = 3f, grip = Grip.Firm }));
            Assert.IsTrue(runner.SetInput(new Pedals { push = 0.5f, hop = true }));
            yield return null;
            runner.SetInput(new Pedals { push = 0.5f });
            yield return Until(() => aimer.pushed == 0.5f && aimer.pushedAt == 3f && aimer.stickYaw == 3f && aimer.hops > 0, 30,
                () => $"both inputs in a tick; it reads {aimer.pushed}, {aimer.pushedAt}, {aimer.stickYaw}, hopped {aimer.hops}");
            var hops = aimer.hops;
            runner.SetInput(new Stick { yaw = 4f });
            yield return Until(() => aimer.stickYaw == 4f && aimer.pushedAt == 4f, 30, "the first set again");
            Assert.AreEqual(0.5f, aimer.pushed, "the other is as it was");
            Assert.AreEqual(Grip.Loose, aimer.grip);
            Assert.AreEqual(hops, aimer.hops, "a bool let go stays so");

            LogAssert.Expect(LogType.Error, new System.Text.RegularExpressions.Regex("SetInput<Vector3>"));
            Assert.IsFalse(runner.SetInput(Vector3.up));

            runner.enabled = false;
            yield return null;
            Assert.IsTrue(runner.SetInput(new Pedals { push = 0.25f }), "kept for the game that starts");
            Assert.IsTrue(runner.SetInput(new Stick { yaw = 5f }), "and this one beside it");
            runner.enabled = true;
            PurrNet.Cheetah.Session.Start(); // Turned on again, a runner with no start flag starts nothing itself
            yield return Until(() => aimer.pushed == 0.25f && aimer.pushedAt == 5f, 30,
                () => $"the game that starts to have both; it reads {aimer.pushed} and {aimer.pushedAt}");
        }

        // A TrackedTransform in an input: as set, but for the step it's sent in; the coarser one off by more
        [UnityTest]
        public IEnumerator ATrackedTransformIsWhereItWasSet()
        {
            var turn = Quaternion.Euler(20f, -130f, 45f);
            var at = new Vector3(0.123456f, 1.654321f, -0.333333f);
            Assert.IsTrue(runner.SetInput(new Pedals { hand = new TrackedTransform(at, turn), knee = new TrackedTransform(at, turn) }));
            var knee = new Vector3(0.12f, 1.65f, -0.33f); // In whole steps of a centimetre
            // (Both, as they go to the tick's values over its frames)
            yield return Until(() => (aimer.handAt - at).magnitude < 0.0002f && (aimer.kneeAt - knee).magnitude < 1e-4f, 30,
                () => $"the hand to be at {at:F6} and the knee at {knee:F6}; they are at {aimer.handAt:F6} and {aimer.kneeAt:F6}");
            Assert.That(Quaternion.Angle(aimer.handTurn, turn), Is.LessThan(0.05f), "turned as it was set");
        }

        // A finger on the screen: counted, Began once, and the ray through it the camera's, where it touched and where
        // it moved to; gone when it lifts
        [UnityTest]
        public IEnumerator AFingersRayIsTheCamerasThroughIt()
        {
            Assert.AreEqual(0, aimer.fingers, "no finger yet");
            var at = new Vector2(Screen.width * 0.25f, Screen.height * 0.75f);
            Finger(0, at);
            var wanted = eye.ScreenPointToRay(new Vector3(at.x, at.y, 0f)).direction;
            yield return Until(() => aimer.fingers == 1 && aimer.touched == 1 && (aimer.fingerAim - wanted).magnitude < 1e-4f, 30,
                () => $"the Aimer to count the finger and aim along {wanted:F4}; it counts {aimer.fingers}, touched {aimer.touched}, aims along {aimer.fingerAim:F4}");
            var to = new Vector2(Screen.width - 1, 0);
            Finger(1, to);
            wanted = eye.ScreenPointToRay(new Vector3(to.x, to.y, 0f)).direction;
            yield return Until(() => (aimer.fingerAim - wanted).magnitude < 1e-4f, 30,
                () => $"the Aimer to aim along {wanted:F4}, through the bottom right corner; it aims along {aimer.fingerAim:F4}");
            Assert.AreEqual(1, aimer.fingers, "still one finger");
            Finger(2, to);
            yield return Until(() => aimer.fingers == 0, 30, () => $"the finger to lift; {aimer.fingers} on the screen");
            Assert.AreEqual(1, aimer.touched, "it touched once");
        }
    }
}
#endif
