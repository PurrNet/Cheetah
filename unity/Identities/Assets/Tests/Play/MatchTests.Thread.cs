// PurrRunner.separateThread: the match goes on as it did with each step on the simulation's own thread, turned on and off
// while it plays, and what a frame with no step of its own read isn't lost.

using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.TestTools;

namespace Identities.Tests
{
    public partial class MatchTests
    {
        [UnityTest]
        public IEnumerator TheMatchGoesOnOnItsOwnThread()
        {
            var health = patient.GetComponent<Health>();
            runner.separateThread = true;
            var steps = runner.Steps;
            // The Patient recovers a point a tick
            yield return Until(() =>
            {
                var has = IntOf(patient, "Identities.Health", "value");
                if (has != int.MinValue) Assert.AreEqual(has, health.value, "the field is the shown step's value");
                return has == 100;
            }, 20, "the Patient to recover on the simulation's own thread");
            Assert.Greater(runner.Steps, steps + 10, "its steps ran there");
            var turned = turner.transform.rotation;
            yield return Until(() => Quaternion.Angle(turned, turner.transform.rotation) > 1f, 10, "the Turner to turn");

            runner.separateThread = false;
            yield return null;
            steps = runner.Steps;
            turned = turner.transform.rotation;
            yield return Until(() => Quaternion.Angle(turned, turner.transform.rotation) > 1f, 10, "the Turner to turn on Unity's thread again");
            Assert.AreEqual(steps, runner.Steps, "none did once it was off");
        }

        [Test]
        public unsafe void AFrameWithNoStepKeepsItsInput()
        {
            PurrEmbedInput before = default, input = default;
            before.keys[1] = before.keysPressed[1] = 4;
            before.mouseButtons = before.mousePressed = 1;
            before.wheelY = 1f;
            before.movedX = 3f;
            before.text[before.textCount++] = 'a';
            before.touchCount = 1;
            ((PurrEmbedTouch*)before.touches)[0] = new PurrEmbedTouch { source = 7 };
            input.keys[1] = 1;
            input.wheelY = 0.5f;
            input.movedX = 2f;
            input.text[input.textCount++] = 'b';
            input.touchCount = 1;
            ((PurrEmbedTouch*)input.touches)[0] = new PurrEmbedTouch { source = 7, phase = 2 };

            PurrInputReader.Add(ref input, ref before);
            input.PressedAreHeld();

            Assert.AreEqual(5, input.keys[1], "a tap is held for the step, beside what is held now");
            Assert.AreEqual(4, input.keysPressed[1]);
            Assert.AreEqual(1, input.mousePressed);
            Assert.AreEqual(1.5f, input.wheelY);
            Assert.AreEqual(5f, input.movedX);
            Assert.AreEqual("ab", $"{(char)input.text[0]}{(char)input.text[1]}");
            Assert.AreEqual(2, input.touchCount);
            Assert.AreEqual(0, ((PurrEmbedTouch*)input.touches)[0].phase, "the touch comes before its end");
            Assert.AreEqual(2, ((PurrEmbedTouch*)input.touches)[1].phase);
        }
    }
}
