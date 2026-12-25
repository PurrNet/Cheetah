using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // Asked once a match has another player's edit to take in, and not before (PurrMatchEdits). A window of its own and
    // not a dialog: a dialog stops the editor, and the match would time out behind it.
    internal sealed class PurrEditsPrompt : EditorWindow
    {
        internal static void Open()
        {
            if (Application.isBatchMode) return; // Unseen: a test answers for itself (PurrMatchEdits.Answer)
            var window = CreateInstance<PurrEditsPrompt>();
            window.titleContent = new GUIContent(PurrMatchEdits.Asked(0));
            var main = EditorGUIUtility.GetMainWindowPosition();
            var size = new Vector2(500, 130);
            window.minSize = window.maxSize = size;
            window.position = new Rect(main.center - size / 2, size);
            window.ShowUtility();
        }

        internal static void Dismiss()
        {
            foreach (var window in Resources.FindObjectsOfTypeAll<PurrEditsPrompt>()) window.Close();
        }

        void OnInspectorUpdate()
        {
            if (!PurrMatchEdits.Asking) Close(); // The match ended, or the scripts loaded
        }

        void OnDestroy() => PurrMatchEdits.Answer("no"); // Closed with no answer is no

        void OnGUI()
        {
            EditorGUILayout.Space();
            EditorGUILayout.LabelField(PurrMatchEdits.Asked(1), EditorStyles.boldLabel);
            EditorGUILayout.LabelField(PurrMatchEdits.Asked(2), EditorStyles.wordWrappedLabel);
            GUILayout.FlexibleSpace();
            using (new EditorGUILayout.HorizontalScope())
            {
                if (GUILayout.Button(new GUIContent(PurrMatchEdits.Asked(3), PurrMatchEdits.Asked(6)))) Say("yes");
                if (GUILayout.Button(new GUIContent(PurrMatchEdits.Asked(4), PurrMatchEdits.Asked(7)))) Say("always");
                if (GUILayout.Button(new GUIContent(PurrMatchEdits.Asked(5), PurrMatchEdits.Asked(8)))) Say("no");
            }
            EditorGUILayout.Space();
        }

        void Say(string answer)
        {
            PurrMatchEdits.Answer(answer);
            Close();
            GUIUtility.ExitGUI();
        }
    }
}
