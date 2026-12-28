using PurrNet.Cheetah.Unity;
using UnityEditor;

namespace PurrNet.Cheetah.Editor
{
    // A PurrEntity has nothing to set: a game's state is in its simulated classes. Its lists are for objects authored as
    // Purr's own literals, which the build still reads, so one that holds something is shown, to be seen and cleared.
    [CustomEditor(typeof(PurrEntity)), CanEditMultipleObjects]
    sealed class PurrEntityEditor : UnityEditor.Editor
    {
        public override void OnInspectorGUI()
        {
            serializedObject.Update();
            Filled(serializedObject.FindProperty(nameof(PurrEntity.components)));
            Filled(serializedObject.FindProperty(nameof(PurrEntity.references)));
            serializedObject.ApplyModifiedProperties();
        }

        // With several objects selected, arraySize is the smallest of theirs
        static void Filled(SerializedProperty list)
        {
            if (list.arraySize > 0 || list.hasMultipleDifferentValues) EditorGUILayout.PropertyField(list, true);
        }
    }
}
