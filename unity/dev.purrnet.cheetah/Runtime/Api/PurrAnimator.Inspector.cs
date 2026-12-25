// PurrAnimator in the Inspector, as Unity shows its own Animator: Controller, Avatar and Apply Root Motion, by Unity's
// labels. It is here, beside the component, because the package's editor assembly doesn't read this one

#if UNITY_EDITOR && PURR_UNITY_ANIMATION
using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah
{
    [CustomEditor(typeof(PurrAnimator)), CanEditMultipleObjects]
    sealed class PurrAnimatorInspector : Editor
    {
        static readonly GUIContent Controller = new GUIContent("Controller", "The Animator Controller or Animator Override Controller the match plays.");
        static readonly GUIContent Avatar = new GUIContent("Avatar", "The Avatar of the model this controller animates.");
        static readonly GUIContent ApplyRootMotion = new GUIContent("Apply Root Motion", "Let the clips' root motion move the object in the match.");

        SerializedProperty controller, avatar, applyRootMotion;

        void OnEnable()
        {
            controller = serializedObject.FindProperty("m_Controller");
            avatar = serializedObject.FindProperty("m_Avatar");
            applyRootMotion = serializedObject.FindProperty("m_ApplyRootMotion");
        }

        public override void OnInspectorGUI()
        {
            serializedObject.Update();
            EditorGUILayout.PropertyField(controller, Controller);
            EditorGUILayout.PropertyField(avatar, Avatar);
            EditorGUILayout.PropertyField(applyRootMotion, ApplyRootMotion);
            serializedObject.ApplyModifiedProperties();
        }
    }
}
#endif
