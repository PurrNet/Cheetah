// The Loops2D scene, played in Unity (Assets/Editor/LoopsSetup2D.cs makes it): a PurrCharacterController2D runs around a
// loop whose halves are on two layers and goes on past it, one too slow for the loop falls off it, one goes up a slope and
// stops at a wall, and one jumps and lands. Each is read as plain C# reads it, from its component and its Transform.
// The scene is not in Build Settings (the match starts in the Physics2D scene), so it is opened by its path, which an
// editor does and a player doesn't: an editor's test.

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

namespace Yard2D.Tests
{
    public class Loops2DTests
    {
        const string Scene = "Assets/Scenes/Loops2D.unity";

        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            Assert.IsNotNull(GameObject.Find("Fast"), "the Loops2D scene has Fast (Assets/Editor/LoopsSetup2D.cs)");
            Runners.Make();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}: {All()}");
                yield return null;
            }
        }

        static Runner2D Its(string name) => GameObject.Find(name).GetComponent<Runner2D>();
        static PurrCharacterController2D Controller(string name) => GameObject.Find(name).GetComponent<PurrCharacterController2D>();

        static string Said(string name)
        {
            var controller = Controller(name);
            var its = Its(name);
            return $"\n{name}: at {its.transform.position:F3}, turned {its.transform.eulerAngles.z:F1}, grounded {controller.isGrounded}, normal {controller.groundNormal:F3}, " +
                   $"speed {controller.groundSpeed:F2}, layers {controller.layerMask.value}, highest {its.highest:F3}, over the top {its.overTheTop}, ticks {its.ticks}";
        }

        static string All() => Said("Fast") + Said("Slow") + Said("Climber") + Said("Hopper");

        [UnityTest]
        public IEnumerator CharactersRunLoopsSlopesAndWalls()
        {
            // Six seconds: Fast is through the loop and at the wall past it, Climber is at its own, and Hopper has landed
            yield return Until(() => Its("Fast").ticks >= 240, 30, "240 ticks");
            foreach (var line in All().Trim().Split('\n')) Debug.Log("[measured] " + line);

            var fast = Its("Fast");
            Assert.IsTrue(fast.overTheTop, "Fast ran upside down over the loop's top");
            Assert.AreEqual(7.5f, fast.highest, 0.1f, "Fast's center at the top of a loop 8 meters high");
            Stands("Fast", 39.5f, 0.5f);
            Assert.AreEqual(1 | 1 << 5, Controller("Fast").layerMask.value, "the trigger at the top switched Fast to the other half");

            var slow = Its("Slow");
            Assert.IsFalse(slow.overTheTop, "Slow is too slow for the loop");
            Assert.Less(slow.highest, 30 + 2.2f, "Slow got no higher than where the loop is too steep to stand on");

            Stands("Climber", 19.5f, 62.5f);
            Stands("Hopper", 0, 90.5f);
            Assert.AreEqual(92, Its("Hopper").highest, 0.15f, "a jump at 6 m/s goes a meter and a half up where gravity is 12");
        }

        static void Stands(string name, float x, float y)
        {
            var controller = Controller(name);
            var at = controller.transform.position;
            Assert.IsTrue(controller.isGrounded, $"{name} stands on the ground{Said(name)}");
            Assert.AreEqual(x, at.x, 0.05f, $"where {name} stands{Said(name)}");
            Assert.AreEqual(y, at.y, 0.05f, $"how high {name} stands{Said(name)}");
            Assert.Less(Vector2.Angle(controller.groundNormal, Vector2.up), 1, $"{name}'s ground is flat{Said(name)}");
            Assert.Less(Quaternion.Angle(controller.transform.rotation, Quaternion.identity), 1, $"{name} is upright{Said(name)}");
        }
    }
}
#endif
