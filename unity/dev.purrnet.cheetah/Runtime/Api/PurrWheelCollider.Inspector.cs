// PurrWheelCollider in the Inspector, as Unity shows its own WheelCollider: the fields by Unity's labels, the package's
// Wheel Mesh above them, and in Play what the match has of the wheel; and in the Scene view the wheel and its
// suspension's travel, where its object or one above it is selected. It is here, beside the component, because the
// package's editor assembly doesn't read this one.

#if UNITY_EDITOR && PURR_UNITY_PHYSICS && PURR_UNITY_VEHICLES
using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah
{
    [CustomEditor(typeof(PurrWheelCollider)), CanEditMultipleObjects]
    sealed class PurrWheelColliderInspector : Editor
    {
        static readonly GUIContent WheelMesh = new GUIContent("Wheel Mesh", "Optional. The object to move with the wheel each frame: on its suspension, steered and turning. Use an object of its own under the PurrRigidbody, beside this one.");
        static readonly GUIContent WheelDampingRate = new GUIContent("Wheel Damping Rate", "How fast the wheel stops turning by itself.");
        static readonly GUIContent SuspensionDistance = new GUIContent("Suspension Distance", "How far the wheel can travel down from its center.");
        static readonly GUIContent ForceAppPointDistance = new GUIContent("Force App Point Distance", "How far above the bottom of the resting wheel its forces push the car. Raise it to make the car roll less.");
        static readonly GUIContent ExcludeLayers = new GUIContent("Exclude Layers", "Layers the wheel doesn't stand on.");

        // The fields in Unity's order; null for the space between its groups
        static readonly (string field, GUIContent label)[] Shown =
        {
            ("m_WheelMesh", WheelMesh), (null, null),
            ("m_Mass", null), ("m_Radius", null), ("m_WheelDampingRate", WheelDampingRate), ("m_SuspensionDistance", SuspensionDistance),
            ("m_ForceAppPointDistance", ForceAppPointDistance), (null, null),
            ("m_Center", null), (null, null),
            ("m_SuspensionSpring", null), ("m_ForwardFriction", null), ("m_SidewaysFriction", null), (null, null),
            ("m_ExcludeLayers", ExcludeLayers),
        };

        static bool infoOpen;

        // Whether one object of a running match is looked at
        bool InPlay => targets.Length == 1 && IdentityHost.Current != null && IdentityHost.Current.Shows((Component)target);

        public override bool RequiresConstantRepaint() => InPlay;

        public override void OnInspectorGUI()
        {
            serializedObject.Update();
            foreach (var (field, label) in Shown)
            {
                if (field == null)
                {
                    EditorGUILayout.Space();
                    continue;
                }
                var p = serializedObject.FindProperty(field);
                EditorGUILayout.PropertyField(p, label ?? new GUIContent(p.displayName), true);
                if (field != "m_WheelMesh") continue;
                foreach (PurrWheelCollider wheel in targets)
                {
                    var why = PurrWheelCollider.WhyNotMoved(wheel, wheel.wheelMesh);
                    if (why == null) continue;
                    EditorGUILayout.HelpBox($"The Wheel Mesh isn't moved: {why}.", MessageType.Warning);
                    break;
                }
            }
            serializedObject.ApplyModifiedProperties();
            if (!InPlay) return;
            // What the match alone knows: shown on a machine that can't change the match too
            GUI.enabled = true;
            infoOpen = EditorGUILayout.Foldout(infoOpen, "Info", true);
            if (!infoOpen) return;
            var shown = (PurrWheelCollider)target;
            using (new EditorGUI.DisabledScope(true))
            {
                EditorGUI.indentLevel++;
                EditorGUILayout.FloatField("Motor Torque", shown.motorTorque);
                EditorGUILayout.FloatField("Brake Torque", shown.brakeTorque);
                EditorGUILayout.FloatField("Steer Angle", shown.steerAngle);
                EditorGUILayout.FloatField("RPM", shown.rpm);
                EditorGUILayout.FloatField("Sprung Mass", shown.sprungMass);
                var grounded = shown.GetGroundHit(out var hit);
                EditorGUILayout.Toggle("Is Grounded", grounded);
                EditorGUILayout.ObjectField("Ground", hit.collider, typeof(Collider), true);
                EditorGUILayout.FloatField("Force", hit.force);
                EditorGUILayout.FloatField("Forward Slip", hit.forwardSlip);
                EditorGUILayout.FloatField("Sideways Slip", hit.sidewaysSlip);
                EditorGUI.indentLevel--;
            }
        }

        static readonly Color Line = new Color32(145, 244, 139, 210); // Unity's own for a collider

        [DrawGizmo(GizmoType.Selected | GizmoType.InSelectionHierarchy)]
        static void Draw(PurrWheelCollider wheel, GizmoType type)
        {
            wheel.Travel(out var top, out var bottom, out var radius);
            wheel.GetWorldPose(out var at, out var turned);
            using (new Handles.DrawingScope(wheel.enabled ? Line : new Color(Line.r, Line.g, Line.b, 0.35f)))
            {
                Handles.DrawWireDisc(at, turned * Vector3.right, radius);
                Handles.DrawLine(at, at + turned * Vector3.up * radius); // Which way it's turned
                Handles.DrawLine(top, bottom);
                Handles.DrawWireDisc(top, turned * Vector3.right, radius * 0.05f);
                Handles.DrawWireDisc(bottom, turned * Vector3.right, radius * 0.05f);
                if (!wheel.GetGroundHit(out var hit)) return;
                Handles.DrawLine(hit.point, hit.point + hit.normal * radius * 0.5f);
            }
        }
    }
}
#endif
