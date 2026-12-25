// The package's joints in the Inspector, as Unity shows its own: every field a kind has, but those the kind says
// nothing with (a fixed joint's anchors and axis, a spring joint's axis), which Unity's own leave out. It is here,
// beside the components, because the package's editor assembly doesn't read this one.

#if UNITY_EDITOR && PURR_UNITY_PHYSICS
using UnityEditor;

namespace PurrNet.Cheetah
{
    [CustomEditor(typeof(PurrJoint), true), CanEditMultipleObjects]
    sealed class PurrJointInspector : Editor
    {
        static readonly string[] Every = { "m_Script" };
        static readonly string[] Fixed = { "m_Script", "m_Anchor", "m_Axis", "m_AutoConfigureConnectedAnchor", "m_ConnectedAnchor" };
        static readonly string[] Spring = { "m_Script", "m_Axis" };

        public override void OnInspectorGUI()
        {
            serializedObject.Update();
            DrawPropertiesExcluding(serializedObject, target is PurrFixedJoint ? Fixed : target is PurrSpringJoint ? Spring : Every);
            serializedObject.ApplyModifiedProperties();
        }
    }
}
#endif
