// A pad's sticks with the Input Manager alone: Unity gives a joystick's axis only under a
// name ProjectSettings/InputManager.asset has, so the runner reads a pad's sticks, triggers and d-pad by entries of its
// own (PurrInputReader.JoystickAxisNames), which the editor adds to the file itself (PurrJoystickAxes: as it loads, as
// Play starts, before a player build). The project reads input with the Input Manager alone and Gate reads
// "Horizontal", whose entries give a joystick's axis. The project's file has the runner's entries; this takes them out
// of the test's copy of it, as a project that never had them, and holds the editor's step, the runner and the build to
// each other. Where the runner reads the pad through the Input System nothing is added (PurrJoystickAxes.Needed): that
// is another compile of the package, which this project isn't.

using System.IO;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;

namespace Identities.EditorTests
{
    public class StickTests
    {
        const string InputManager = "ProjectSettings/InputManager.asset";

        [Test]
        public void TheEditorAddsTheRunnersJoystickAxesItself()
        {
            var had = Text();
            Remove();
            try
            {
                // Missing: from the file, to the editor's step and to the runner
                var without = Text();
                foreach (var name in PurrInputReader.JoystickAxisNames)
                    StringAssert.DoesNotContain("m_Name: " + name + "\n", without, "taken out of the copy's file");
                CollectionAssert.AreEqual(PurrInputReader.JoystickAxisNames, PurrJoystickAxes.Missing());
                Assert.AreEqual(0, PurrInputReader.JoystickAxesThere(), "the runner finds none of its entries");
                Assert.IsTrue(PurrJoystickAxes.Needed, "the project reads input with the Input Manager alone");

                // The build asks for nothing: the editor adds them before anything is played or built
                Assert.IsTrue(PurrBuild.Now(), "the game builds: " + Said());
                Assert.IsFalse(PurrBuild.Messages.Any(m => m.text.Contains("stick")), "nothing said of a stick: " + Said());

                // The editor's step adds the eight, saves the file, and says nothing
                Assert.AreEqual(8, Silently(PurrJoystickAxes.Ensure));
                Assert.AreEqual(0, PurrJoystickAxes.Missing().Count);
                var saved = Text();
                foreach (var name in PurrInputReader.JoystickAxisNames) StringAssert.Contains("m_Name: " + name + "\n", saved, "saved to the file");
                Assert.AreEqual(had, saved, "the file as the project had it: its own entries as they were, the runner's after them");
                StringAssert.Contains("m_Name: Ring\n", saved, "the project's own entries stay");
                var tenth = Entry("Purr Joystick 10th Axis");
                Assert.AreEqual(2, tenth.FindPropertyRelative("type").intValue, "a joystick's axis");
                Assert.AreEqual(9, tenth.FindPropertyRelative("axis").intValue, "the 10th");
                Assert.AreEqual(0, tenth.FindPropertyRelative("joyNum").intValue, "of any joystick");
                Assert.AreEqual(0.125f, Entry("Purr Joystick X Axis").FindPropertyRelative("dead").floatValue, "a stick's dead zone");

                // Asked again, it adds nothing and writes nothing
                Assert.AreEqual(0, Silently(PurrJoystickAxes.Ensure));
                Assert.AreEqual(saved, Text(), "the file is as the first time left it");

                // The runner finds them, and the build says nothing
                Assert.AreEqual((1 << PurrInputReader.JoystickAxisNames.Length) - 1, PurrInputReader.JoystickAxesThere(), "the runner finds every one");
                Assert.IsTrue(PurrBuild.Now(), "the game builds: " + Said());
                Assert.IsFalse(PurrBuild.Messages.Any(m => m.text.Contains("stick")), "nothing said of a stick: " + Said());
            }
            finally
            {
                // The copy as the project has it
                if (PurrJoystickAxes.Missing().Count > 0) PurrJoystickAxes.Ensure();
            }
        }

        // What `step` returns, holding that it put nothing in the Console
        static int Silently(System.Func<int> step)
        {
            var said = new System.Collections.Generic.List<string>();
            Application.LogCallback heard = (text, _, type) => said.Add(type + ": " + text);
            Application.logMessageReceived += heard;
            try
            {
                var added = step();
                Assert.IsEmpty(said, "nothing in the Console");
                return added;
            }
            finally
            {
                Application.logMessageReceived -= heard;
            }
        }

        static string Text()
        {
            return File.ReadAllText(InputManager).Replace("\r\n", "\n");
        }

        static string Said()
        {
            return string.Join("\n", PurrBuild.Messages.Select(m => m.text));
        }

        static SerializedProperty Entry(string name)
        {
            var axes = new SerializedObject(AssetDatabase.LoadAllAssetsAtPath(InputManager)[0]).FindProperty("m_Axes");
            for (var i = 0; i < axes.arraySize; i++)
            {
                var entry = axes.GetArrayElementAtIndex(i);
                if (entry.FindPropertyRelative("m_Name").stringValue == name) return entry;
            }
            Assert.Fail($"{InputManager} has no {name}");
            return null;
        }

        // The runner's entries out of the copy's file, saved
        static void Remove()
        {
            var manager = new SerializedObject(AssetDatabase.LoadAllAssetsAtPath(InputManager)[0]);
            var axes = manager.FindProperty("m_Axes");
            for (var i = axes.arraySize - 1; i >= 0; i--)
            {
                if (PurrInputReader.JoystickAxisNames.Contains(axes.GetArrayElementAtIndex(i).FindPropertyRelative("m_Name").stringValue))
                    axes.DeleteArrayElementAtIndex(i);
            }
            manager.ApplyModifiedPropertiesWithoutUndo();
            AssetDatabase.SaveAssets();
        }
    }
}
