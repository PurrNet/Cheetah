// PurrRigidbody2D in the Inspector: its fields as Unity shows them, and in a running match what the match alone knows of
// the body, as Unity's own Info has it. Beside the component, because the package's editor assembly doesn't read this
// one.

#if UNITY_EDITOR && PURR_UNITY_PHYSICS2D
using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah
{
    [CustomEditor(typeof(PurrRigidbody2D)), CanEditMultipleObjects]
    sealed class PurrRigidbody2DInspector : Editor
    {
        static bool infoOpen;

        bool InPlay => targets.Length == 1 && IdentityHost.Current != null && IdentityHost.Current.Shows((Component)target);

        public override void OnInspectorGUI()
        {
            DrawDefaultInspector();
            if (!InPlay) return;
            GUI.enabled = true; // On a machine that can't change the match too
            infoOpen = EditorGUILayout.Foldout(infoOpen, "Info", true);
            if (!infoOpen) return;
            var body = (PurrRigidbody2D)target;
            using (new EditorGUI.DisabledScope(true))
            {
                EditorGUI.indentLevel++;
                EditorGUILayout.Vector2Field("Position", body.position);
                EditorGUILayout.FloatField("Rotation", body.rotation);
                EditorGUILayout.Vector2Field("Velocity", body.linearVelocity);
                EditorGUILayout.FloatField("Angular Velocity", body.angularVelocity);
                EditorGUILayout.Toggle("Sleeping", body.IsSleeping());
                EditorGUI.indentLevel--;
            }
        }

        public override bool RequiresConstantRepaint() => InPlay;
    }
}
#endif
