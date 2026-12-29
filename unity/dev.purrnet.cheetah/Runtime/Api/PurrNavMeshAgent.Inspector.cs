// PurrNavMeshAgent in the Inspector, as Unity shows its own NavMeshAgent: the same fields by the same labels, its agent type
// and its areas picked by their names, and in Play what the match has of its walk; and in the Scene view how big it is and,
// in Play, the path it walks. It is here, beside the component, because the package's editor assembly doesn't read this one

#if UNITY_EDITOR
using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah
{
    [CustomEditor(typeof(PurrNavMeshAgent)), CanEditMultipleObjects]
    sealed class PurrNavMeshAgentInspector : Editor
    {
        // The fields in Unity's order; a heading before each of its groups
        static readonly (string field, GUIContent label, string heading)[] Shown =
        {
            ("m_AgentTypeID", new GUIContent("Agent Type", "Whose NavMeshes it walks."), null),
            ("m_BaseOffset", new GUIContent("Base Offset", "How far above the ground the object's own place is."), null),
            ("m_Speed", new GUIContent("Speed", "The fastest it walks, in meters per second."), "Steering"),
            ("m_AngularSpeed", new GUIContent("Angular Speed", "The fastest it turns, in degrees per second."), null),
            ("m_Acceleration", new GUIContent("Acceleration", "How fast it gains and loses speed, in meters per second each second."), null),
            ("m_StoppingDistance", new GUIContent("Stopping Distance", "With this much of its path left it begins to stop."), null),
            ("m_AutoBraking", new GUIContent("Auto Braking", "Slow down when it comes to the destination."), null),
            ("m_Radius", new GUIContent("Radius", "How near a corner of its path it comes before it turns to the next."), "Size"),
            ("m_Height", new GUIContent("Height", "How tall it is. It's put on ground up to four times as far off as this, and 8 meters at least."), null),
            ("m_WalkableMask", new GUIContent("Area Mask", "The areas it walks."), "Path Finding"),
            ("m_UpdatePosition", new GUIContent("Update Position", "Move the object. Turn it off to move the object in code, by nextPosition."), "Object"),
            ("m_UpdateRotation", new GUIContent("Update Rotation", "Turn the object the way it walks."), null),
        };

        static bool infoOpen;

        // Whether one object of a running match is looked at
        bool InPlay => targets.Length == 1 && IdentityHost.Current != null && IdentityHost.Current.Shows((Component)target);

        public override bool RequiresConstantRepaint() => InPlay;

        public override void OnInspectorGUI()
        {
            serializedObject.Update();
            foreach (var (field, label, heading) in Shown)
            {
                if (heading != null)
                {
                    EditorGUILayout.Space();
                    EditorGUILayout.LabelField(heading, EditorStyles.boldLabel);
                }
                var p = serializedObject.FindProperty(field);
                if (field == "m_AgentTypeID") AgentType(p, label);
                else if (field == "m_WalkableMask") Areas(p, label);
                else EditorGUILayout.PropertyField(p, label);
            }
            serializedObject.ApplyModifiedProperties();
            if (!InPlay) return;
            // What the match alone knows: shown on a machine that can't change the match too
            GUI.enabled = true;
            infoOpen = EditorGUILayout.Foldout(infoOpen, "Info", true);
            if (!infoOpen) return;
            var shown = (PurrNavMeshAgent)target;
            using (new EditorGUI.DisabledScope(true))
            {
                EditorGUI.indentLevel++;
                EditorGUILayout.Toggle("Is On NavMesh", shown.isOnNavMesh);
                EditorGUILayout.Toggle("Has Path", shown.hasPath);
                EditorGUILayout.EnumPopup("Path Status", shown.pathStatus);
                EditorGUILayout.Toggle("Is Stopped", shown.isStopped);
                EditorGUILayout.Vector3Field("Destination", shown.destination);
                EditorGUILayout.FloatField("Remaining Distance", shown.remainingDistance);
                EditorGUILayout.Vector3Field("Velocity", shown.velocity);
                EditorGUI.indentLevel--;
            }
        }

#if PURR_UNITY_AI
        static void AgentType(SerializedProperty p, GUIContent label)
        {
            int count = UnityEngine.AI.NavMesh.GetSettingsCount(), at = -1;
            var ids = new int[count];
            var names = new GUIContent[count];
            for (var i = 0; i < count; i++)
            {
                ids[i] = UnityEngine.AI.NavMesh.GetSettingsByIndex(i).agentTypeID;
                names[i] = new GUIContent(UnityEngine.AI.NavMesh.GetSettingsNameFromID(ids[i]));
                if (ids[i] == p.intValue) at = i;
            }
            var place = EditorGUILayout.GetControlRect();
            using (var property = new EditorGUI.PropertyScope(place, label, p))
            {
                EditorGUI.BeginChangeCheck();
                at = EditorGUI.Popup(place, property.content, at, names);
                if (EditorGUI.EndChangeCheck() && at >= 0) p.intValue = ids[at];
            }
            if (at < 0 && !p.hasMultipleDifferentValues)
                EditorGUILayout.HelpBox("The project has no such agent type anymore. Pick one of the Navigation window's.", MessageType.Warning);
        }

        // A bit each of the areas that have a name, where the mask has one for each of the 32
        static void Areas(SerializedProperty p, GUIContent label)
        {
#if UNITY_6000_0_OR_NEWER
            var names = UnityEngine.AI.NavMesh.GetAreaNames();
#else
            var names = GameObjectUtility.GetNavMeshAreaNames();
#endif
            var picked = 0;
            for (var i = 0; i < names.Length; i++)
            {
                if ((p.intValue & (1 << UnityEngine.AI.NavMesh.GetAreaFromName(names[i]))) != 0) picked |= 1 << i;
            }
            if (p.intValue == -1) picked = -1;
            var place = EditorGUILayout.GetControlRect();
            using (var property = new EditorGUI.PropertyScope(place, label, p))
            {
                EditorGUI.BeginChangeCheck();
                picked = EditorGUI.MaskField(place, property.content, picked, names);
                if (!EditorGUI.EndChangeCheck()) return;
                var mask = picked == -1 ? -1 : 0;
                for (var i = 0; i < names.Length && picked != -1; i++)
                {
                    if ((picked & (1 << i)) != 0) mask |= 1 << UnityEngine.AI.NavMesh.GetAreaFromName(names[i]);
                }
                p.intValue = mask;
            }
        }
#else
        static void AgentType(SerializedProperty p, GUIContent label) => EditorGUILayout.PropertyField(p, label);
        static void Areas(SerializedProperty p, GUIContent label) => EditorGUILayout.PropertyField(p, label);
#endif

        static readonly Color Line = new Color32(145, 244, 139, 210); // Unity's own for a collider
        static readonly Color Way = new Color(1f, 0.6f, 0.05f, 0.9f);

        [DrawGizmo(GizmoType.Selected | GizmoType.Active)]
        static void Draw(PurrNavMeshAgent agent, GizmoType type)
        {
            var at = agent.transform;
            var feet = at.position - Vector3.up * (agent.baseOffset * Mathf.Abs(at.lossyScale.y));
            var top = feet + Vector3.up * agent.height;
            var radius = agent.radius;
            using (new Handles.DrawingScope(agent.enabled ? Line : new Color(Line.r, Line.g, Line.b, 0.35f)))
            {
                Handles.DrawWireDisc(feet, Vector3.up, radius);
                Handles.DrawWireDisc(top, Vector3.up, radius);
                foreach (var side in new[] { Vector3.left, Vector3.right, Vector3.forward, Vector3.back }) Handles.DrawLine(feet + side * radius, top + side * radius);
            }
            var corners = agent.corners;
            if (corners.Length < 2) return;
            using (new Handles.DrawingScope(Way)) Handles.DrawAAPolyLine(4f, corners);
        }
    }
}
#endif
