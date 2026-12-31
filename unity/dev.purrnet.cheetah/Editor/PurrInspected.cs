using System.Collections.Generic;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // The objects an Inspector shows in Play have the match's values in every field of their simulated classes, whether
    // plain C# reads them or not (PurrIdentities.Inspect). An object no Inspector shows costs nothing. A value changed
    // there is written into the match (PurrInspectedEdits); where this machine can't change the match, the component is
    // greyed, as any Unity won't have edited is, and why is under the object's name.
    [InitializeOnLoad]
    static class PurrInspected
    {
        const double Every = 0.05; // Seconds between looks: Unity draws an Inspector again ten times a second in Play

        // Every GameObject header drawn, a locked Inspector's and a Properties window's too: Unity destroys an
        // Inspector's editor as it shows another object or closes
        static readonly HashSet<UnityEditor.Editor> editors = new HashSet<UnityEditor.Editor>();
        static double lookedAt;
        static int editedAt = -1; // The frame a value was changed in: the packet in hand is from before it
        // A Consensus room has a change a moment later, and what plain C# reads is the value from before it till then: the
        // objects are filled every frame meanwhile, so that no Inspector draws that one
        static double editedTill;

        // The components greyed here, and those the last look left so
        static HashSet<Component> greyed = new HashSet<Component>(), greying = new HashSet<Component>();

        static PurrInspected()
        {
            if (AssetDatabase.IsAssetImportWorkerProcess() || Application.isBatchMode) return;
            UnityEditor.Editor.finishedDefaultHeaderGUI += Drawn;
            EditorApplication.update += Update;
            EditorApplication.playModeStateChanged += change =>
            {
                editedAt = -1; // Frames are counted from the start in each Play
                fixedSince = editedTill = 0;
                if (change != PlayModeStateChange.ExitingPlayMode) return;
                editors.Clear();
                owners.Clear();
                greying.Clear();
                Greyed();
            };
        }

        internal static void Edited()
        {
            editedAt = Time.frameCount;
            editedTill = EditorApplication.timeSinceStartup + 1;
        }

        static void Drawn(UnityEditor.Editor editor)
        {
            // One newly shown is filled before its components are drawn, which is after its header
            if (editor.target is GameObject && editors.Add(editor) && Application.isPlaying) Fill(editor);
            Owned(editor);
        }

        // Who owns the object and its entity's ID, under its name, as a NetworkIdentity's Inspector says them. Decided as
        // the layout is
        static readonly Dictionary<UnityEditor.Editor, (string owner, string id, string why)> owners = new Dictionary<UnityEditor.Editor, (string, string, string)>();

        static void Owned(UnityEditor.Editor editor)
        {
            if (!Application.isPlaying) return;
            if (Event.current.type == EventType.Layout) owners[editor] = editor.targets.Length == 1 ? (Owner(editor.target as GameObject), Id(editor.target as GameObject), Held(editor.target as GameObject)) : default;
            if (!owners.TryGetValue(editor, out var said)) return;
            if (said.why != null) EditorGUILayout.HelpBox("These values can't be changed now: " + said.why, MessageType.None);
            if (said.owner != null) EditorGUILayout.LabelField("Owner", said.owner);
            if (said.id == null) return;
            using (new EditorGUILayout.HorizontalScope())
            {
                EditorGUILayout.PrefixLabel("Entity ID");
                EditorGUILayout.SelectableLabel(said.id, GUILayout.Height(EditorGUIUtility.singleLineHeight), GUILayout.MinWidth(0));
            }
        }

        /// <summary>The player who owns the match's entity the object shows, null where it shows none.</summary>
        internal static string Owner(GameObject go)
        {
            if (go == null || !go.TryGetComponent<PurrEntity>(out var view) || !view.showing || view.local) return null;
            var place = view.runner.OwnerPlaceOf(view.Row);
            return place == 0 ? "None" : PurrStatusGUI.PlayerName(view.runner, place);
        }

        /// <summary>The entity the object shows, as logs write it, null where it shows none.</summary>
        internal static string Id(GameObject go)
        {
            if (go == null || !go.TryGetComponent<PurrEntity>(out var view) || !view.showing) return null;
            return view.local ? view.entity.localId.ToString() : view.entity.id.ToString();
        }

        /// <summary>Why the match's values on the object can't be changed now, null where they can, or where it has none.</summary>
        internal static string Fixed(GameObject go)
        {
            if (go == null || !go.TryGetComponent<PurrEntity>(out var view) || !view.showing || view.local) return null;
            return PurrInspection.MatchEditable(view.runner, out var why) ? null : why;
        }

        // The same once the match has been so for half a second: a player who joins is in no editor until their machine
        // says so
        static string Held(GameObject go) => fixedSince != 0 && EditorApplication.timeSinceStartup - fixedSince >= 0.5 ? Fixed(go) : null;

        static double fixedSince; // 0 while it can be changed

        static void Update()
        {
            var now = EditorApplication.timeSinceStartup;
            if ((editors.Count == 0 && greyed.Count == 0) || !Application.isPlaying || (now >= editedTill && now - lookedAt < Every)) return;
            if (editedAt == Time.frameCount) return;
            lookedAt = now;
            if (PurrRunner.current == null || PurrInspection.MatchEditable(PurrRunner.current, out _)) fixedSince = 0;
            else if (fixedSince == 0) fixedSince = now;
            if (editors.RemoveWhere(editor => editor == null) > 0) owners.Clear();
            foreach (var editor in editors) Fill(editor);
            Greyed();
        }

        // Ends a look: what it greyed stays so, and what only one before it did can be edited again (an object no
        // Inspector shows now, or a match this machine has come to run)
        internal static void Greyed()
        {
            foreach (var one in greyed)
            {
                if (one != null && !greying.Contains(one)) one.hideFlags &= ~HideFlags.NotEditable;
            }
            (greyed, greying) = (greying, greyed);
            greying.Clear();
        }

        static readonly List<Component> components = new List<Component>();

        static void Grey(GameObject go, PurrEntity view)
        {
            // A local entity is this machine's own, whoever runs the match
            var editable = view.local || PurrInspection.MatchEditable(view.runner, out _);
            go.GetComponents(components);
            PurrObjectHint hint = null;
            foreach (var one in components)
            {
                if (one == null || one is Transform || one is PurrEntity || one is PurrComponent) continue;
                if (PurrRunner.InspectedClasses?.Invoke(one) != null || PurrInspectedBodies.Is(one))
                {
                    if (editable) continue;
                }
                // A collider, a joint, an animator: the match's was made from what it has, and takes no change of it
                else if (PurrObjectHintsGUI.Badge(hint ??= PurrObjectHintsGUI.Inspected(go), one)?.word != PurrHintWord.Simulated) continue;
                if ((one.hideFlags & HideFlags.NotEditable) != 0 && !greyed.Contains(one)) continue; // Not by us
                one.hideFlags |= HideFlags.NotEditable;
                greying.Add(one);
                greyed.Add(one);
            }
        }

        static void Fill(UnityEditor.Editor editor)
        {
            foreach (var target in editor.targets) Fill(target as GameObject);
        }

        /// <summary>Has every field of the object's simulated classes hold the frame's value, greyed where it can't be changed.</summary>
        internal static void Fill(GameObject go)
        {
            if (go == null || !go.TryGetComponent<PurrEntity>(out var view) || !view.showing) return;
            PurrRunner.Inspected?.Invoke(view);
            go.GetComponents(components);
            foreach (var one in components)
            {
                if (one != null && PurrInspectedBodies.Is(one)) PurrInspectedBodies.Fill(one, view);
            }
            Grey(go, view);
        }
    }
}
