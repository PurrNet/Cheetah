// What the runner reads of Unity's input, held to what the lowering reads it as:
// on the Input Manager's path a joystick button by Unity's number is the embed's pad
// button the lowering names for that number (`KeyCode.JoystickButton6` and "joystick button 6" are Select).

using NUnit.Framework;
using PurrNet.Cheetah.Unity;

namespace Identities.EditorTests
{
    public class InputReaderTests
    {
        [Test]
        public void HoldUsesInputSystemKeyNames()
        {
            PurrEmbedInput input = default;
            Assert.IsFalse(input.Hold("2"));
            Assert.IsFalse(input.Hold("Alpha2"));
            Assert.IsTrue(input.Hold("digit2"));
            Assert.IsTrue(input.Hold("numpad2"));
            Assert.IsTrue(input.Hold("leftShift"));
        }

        [Test]
        public void JoystickButtonsByNumberAreTheLoweringsButtons()
        {
            // The embed's pad buttons by their bits (purr/devices.h), and what the lowering reads Unity's joystick
            // buttons 0 to 9 as (compiler/csharp/Lowering/Lowerer.Identity.Input.cs, JoystickButtons)
            string[] embed = { "buttonSouth", "buttonEast", "buttonWest", "buttonNorth", "leftShoulder", "rightShoulder", "leftStickButton", "rightStickButton", "start", "select" };
            string[] lowered = { "buttonSouth", "buttonEast", "buttonWest", "buttonNorth", "leftShoulder", "rightShoulder", "select", "start", "leftStickButton", "rightStickButton" };
            Assert.AreEqual(lowered.Length, PurrInputReader.JoystickButtonBits.Length);
            for (var b = 0; b < lowered.Length; b++)
                Assert.AreEqual(lowered[b], embed[PurrInputReader.JoystickButtonBits[b]], $"Unity's joystick button {b}");
        }

        // What was held as the game lost the focus is let go until it's pressed again: a key, a mouse's button and a pad's
        [Test]
        public void LosingTheFocusLetsGoOfKeysAndButtons()
        {
            // A frame's input with W and D, the right button and the pad's Start held, W pressed again in it or not
            unsafe PurrEmbedInput Frame(bool held, bool pressed = false)
            {
                PurrEmbedInput input = default;
                if (held)
                {
                    input.Hold("w");
                    input.Hold("d");
                    input.mouseButtons = 1u << 1;
                    input.gamepadButtons = 1u << 8;
                }
                if (pressed) input.keysPressed[22 >> 3] = 1 << (22 & 7);
                PurrInputReader.LetGo(ref input);
                return input;
            }
            unsafe bool Held(PurrEmbedInput input, int key) => (input.keys[key >> 3] & (1 << (key & 7))) != 0;
            (bool, bool, uint, uint) All(PurrEmbedInput input) => (Held(input, 22), Held(input, 3), input.mouseButtons, input.gamepadButtons);

            var everything = (true, true, 2u, 256u);
            Assert.AreEqual(everything, All(Frame(true)));
            PurrInputReader.FocusChanged(false);
            Assert.AreEqual((false, false, 0u, 0u), All(Frame(true)));
            PurrInputReader.FocusChanged(true);
            Assert.AreEqual((false, false, 0u, 0u), All(Frame(true)), "still down as the game has the focus again");
            Assert.AreEqual((true, false, 0u, 0u), All(Frame(true, pressed: true)), "W pressed again");
            Assert.AreEqual((true, false, 0u, 0u), All(Frame(true)), "and held");
            Frame(false);
            Assert.AreEqual(everything, All(Frame(true)), "all let go once, and pressed again");
        }

        // The runner's own entries for a pad's axes (the Input Manager alone: StickTests) read each of Unity's axes as
        // the part of the devices the lowering reads that axis as (Lowerer.Identity.Axes.cs, AxisParts: a joystick's
        // axis by its number), so a game's name of the same axis reads what the runner put there
        [Test]
        public void JoystickAxesByNumberAreTheLoweringsParts()
        {
            // What the runner fills from each of its entries, as the devices have it (the embed's sticks are y down),
            // and what the lowering reads Unity's joystick axes 0 to 9 as
            string[] runner = { "leftStick.x", "-leftStick.y", "rightStick.x", "-rightStick.y", "dpad across", "dpad up", "leftTrigger", "rightTrigger" };
            string[] lowered = { "leftStick.x", "-leftStick.y", "leftTrigger - rightTrigger", "rightStick.x", "-rightStick.y", "dpad across", "dpad up", null, "leftTrigger", "rightTrigger" };
            Assert.AreEqual(runner.Length, PurrInputReader.JoystickAxisNames.Length);
            Assert.AreEqual(runner.Length, PurrInputReader.JoystickAxisNumbers.Length);
            for (var i = 0; i < runner.Length; i++)
                Assert.AreEqual(lowered[PurrInputReader.JoystickAxisNumbers[i]], runner[i], PurrInputReader.JoystickAxisNames[i]);
        }
    }
}
