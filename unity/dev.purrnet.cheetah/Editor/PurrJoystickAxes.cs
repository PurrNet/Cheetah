using System;
using System.Collections.Generic;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.Build.Reporting;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // The runner's joystick entries in the project's Input Manager, added on the developer's behalf.
    // With Unity's Input Manager alone, Unity gives a game a joystick's axis only under a name
    // ProjectSettings/InputManager.asset has, so the runner reads a pad's sticks, triggers and d-pad by entries of its
    // own (PurrInputReader.JoystickAxisNames). Where the project reads input so (not where the runner reads the pad
    // through the Input System, ReadsPadItself), this adds the ones the file lacks, as PurrCSharp writes csc.rsp: once a
    // session as the editor loads, as Play starts, and before a player build, which carries the file. It adds only what
    // is missing, through Unity's own serialization of the file, leaves the project's own entries as they are, and says
    // nothing; a file it can't write is a warning that says how to mend it.
    [InitializeOnLoad]
    static class PurrJoystickAxes
    {
        const string AssetPath = "ProjectSettings/InputManager.asset";
        const string LoadedKey = "PurrNet.Cheetah.JoystickAxesEnsured";
        const string WarnedKey = "PurrNet.Cheetah.JoystickAxesUnwritable";

        // The sticks' dead zone, the Input System's own default for a stick (InputSettings.defaultDeadzoneMin), so
        // the pad reads alike with either; the triggers and the d-pad rest at 0 and have none. A stick
        // resting a little off 0 would otherwise send a new number every tick.
        const float StickDeadZone = 0.125f;

        static PurrJoystickAxes()
        {
            if (PurrSettings.OnlyReads) return;
            EditorApplication.playModeStateChanged += state =>
            {
                if (state == PlayModeStateChange.ExitingEditMode) Ensure();
            };
            // Once a session as the editor loads, so the file has them before anything is played or built (and in
            // version control with the rest); a domain reload after that asks nothing
            if (SessionState.GetBool(LoadedKey, false) || EditorApplication.isPlayingOrWillChangePlaymode) return;
            SessionState.SetBool(LoadedKey, true);
            Ensure();
        }

        /// <summary>Whether the runner reads a pad's sticks by the Input Manager's entries: the project reads input with it, and not the pad through the Input System.</summary>
        internal static bool Needed =>
#if ENABLE_LEGACY_INPUT_MANAGER
            !PurrInputReader.ReadsPadItself;
#else
            false;
#endif

        /// <summary>Adds the runner's entries the file lacks where they are Needed, and saves it. Returns how many it added.</summary>
        internal static int Ensure()
        {
            return Needed ? Add() : 0;
        }

        /// <summary>The runner's entries that ProjectSettings/InputManager.asset lacks, in their order.</summary>
        internal static List<string> Missing()
        {
            var axes = Manager()?.FindProperty("m_Axes");
            return axes != null && axes.isArray ? Missing(axes) : new List<string>(PurrInputReader.JoystickAxisNames);
        }

        static int Add()
        {
            var manager = Manager();
            var axes = manager?.FindProperty("m_Axes");
            // No InputManager Unity reads yet (a project's first import): Play or a build asks again
            if (axes == null || !axes.isArray) return 0;
            var missing = Missing(axes);
            if (missing.Count == 0) return 0;
            if (!AssetDatabase.MakeEditable(AssetPath))
            {
                if (!SessionState.GetBool(WarnedKey, false))
                {
                    SessionState.SetBool(WarnedKey, true);
                    Debug.LogWarning($"Purr: {AssetPath} can't be written, so gamepad sticks, triggers and the d-pad read as 0. Make the file writable (check it out in version control) and press Play again to add the {missing.Count} missing entries.", manager.targetObject);
                }
                return 0;
            }
            foreach (var name in missing)
            {
                axes.arraySize++;
                Set(axes.GetArrayElementAtIndex(axes.arraySize - 1), Array.IndexOf(PurrInputReader.JoystickAxisNames, name));
            }
            manager.ApplyModifiedPropertiesWithoutUndo();
            // SaveAssetIfDirty writes no ProjectSettings file, and SaveToSerializedFileAndForget refuses the live
            // settings object: SaveAssets, which saves the project's other unsaved assets too, only ever where an entry
            // was missing (a project's first load, in practice)
            AssetDatabase.SaveAssets();
            return missing.Count;
        }

        static SerializedObject Manager()
        {
            var assets = AssetDatabase.LoadAllAssetsAtPath(AssetPath);
            return assets.Length > 0 && assets[0] != null ? new SerializedObject(assets[0]) : null;
        }

        static List<string> Missing(SerializedProperty axes)
        {
            var missing = new List<string>(PurrInputReader.JoystickAxisNames);
            for (var i = 0; i < axes.arraySize && missing.Count > 0; i++)
            {
                var name = axes.GetArrayElementAtIndex(i).FindPropertyRelative("m_Name");
                if (name != null) missing.Remove(name.stringValue);
            }
            return missing;
        }

        // Every field of an entry: one made by growing the array starts as a copy of the last
        static void Set(SerializedProperty entry, int i)
        {
            Text(entry, "m_Name", PurrInputReader.JoystickAxisNames[i]);
            Text(entry, "descriptiveName", $"PurrNet Cheetah reads {PurrInputReader.JoystickAxisParts[i]} by it");
            Text(entry, "descriptiveNegativeName", "");
            Text(entry, "negativeButton", "");
            Text(entry, "positiveButton", "");
            Text(entry, "altNegativeButton", "");
            Text(entry, "altPositiveButton", "");
            Number(entry, "gravity", 0f);
            Number(entry, "dead", i < 4 ? StickDeadZone : 0f);
            Number(entry, "sensitivity", 1f);
            Whole(entry, "snap", 0);
            Whole(entry, "invert", 0);
            Whole(entry, "type", 2); // Joystick Axis
            Whole(entry, "axis", PurrInputReader.JoystickAxisNumbers[i]);
            Whole(entry, "joyNum", 0); // Get Motion from all Joysticks: the player's one pad
        }

        static SerializedProperty Field(SerializedProperty entry, string name)
        {
            var field = entry.FindPropertyRelative(name);
            if (field == null) throw new InvalidOperationException($"{AssetPath}'s entries have no {name} in this Unity version. Nothing was saved");
            return field;
        }

        static void Text(SerializedProperty entry, string name, string value)
        {
            Field(entry, name).stringValue = value;
        }

        static void Number(SerializedProperty entry, string name, float value)
        {
            Field(entry, name).floatValue = value;
        }

        // An int, an enum or a flag, as this Unity serializes the field
        static void Whole(SerializedProperty entry, string name, int value)
        {
            var field = Field(entry, name);
            if (field.propertyType == SerializedPropertyType.Boolean) field.boolValue = value != 0;
            else field.intValue = value;
        }

        // Before a player build, which carries the file: a build from a terminal (-executeMethod) has no Play before it
        sealed class BeforeBuild : IPreprocessBuildWithReport
        {
            public int callbackOrder => 0;

            public void OnPreprocessBuild(BuildReport report)
            {
                Ensure();
            }
        }
    }
}
