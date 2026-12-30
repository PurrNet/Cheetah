#if PURR_UNITY_AI
using System;
using UnityEditor;
using UnityEngine;
using UnityEngine.AI;

namespace PurrNet.Cheetah.Editor
{
    // "Make Simulated (PurrNavMeshAgent)": a right-click on a NavMeshAgent's header in the Inspector. The match's agent is
    // the package's PurrNavMeshAgent, and Unity's own walks on this machine alone: this puts a PurrNavMeshAgent on the
    // object with the NavMeshAgent's settings, and removes the NavMeshAgent, as PurrBodies does a Rigidbody.
    static class PurrAgentMenu
    {
        const string Menu = "CONTEXT/NavMeshAgent/Make Simulated (PurrNavMeshAgent)";

        // What both save under the same name
        static readonly string[] Same =
        {
            "m_AgentTypeID", "m_BaseOffset", "m_Speed", "m_AngularSpeed", "m_Acceleration", "m_StoppingDistance", "m_AutoBraking",
            "m_Radius", "m_Height", "m_ObstacleAvoidanceType", "m_AutoRepath", "m_WalkableMask", "m_Enabled",
        };

        // ...and what Unity's has besides, on unless it was turned off: what's said of one that was
        static readonly (string field, string says)[] Unitys =
        {
            ("m_AutoTraverseOffMeshLink", "Auto Traverse Off Mesh Link was off, but the match's agents don't cross links yet. To take one over a gap, call Warp with a point on the other side."),
        };

        // The package's component: the editor's assembly is built without the game's API, which has it
        static Type Twin => Type.GetType("PurrNet.Cheetah.PurrNavMeshAgent, PurrNet.Cheetah.Api");

        [MenuItem(Menu)]
        static void MakeThis(MenuCommand command)
        {
            if (command.context is NavMeshAgent agent && agent != null) MakeSimulated(agent, true);
        }

        [MenuItem(Menu, true)]
        static bool CanMakeThis(MenuCommand command) =>
            command.context is NavMeshAgent agent && agent != null && Twin != null && !agent.TryGetComponent(Twin, out _);

        /// <summary>
        /// The object's PurrNavMeshAgent, with the NavMeshAgent's settings, and the NavMeshAgent removed; one that another
        /// component requires stays, turned off, and that is said.
        /// </summary>
        internal static Component MakeSimulated(NavMeshAgent agent, bool undo)
        {
            var twin = Twin;
            if (agent == null || twin == null) return null;
            var made = agent.TryGetComponent(twin, out var had) ? had : undo ? Undo.AddComponent(agent.gameObject, twin) : agent.gameObject.AddComponent(twin);
            var from = new SerializedObject(agent);
            var to = new SerializedObject(made);
            var fields = new System.Collections.Generic.List<(string, string)>();
            void Copy(string name, string its)
            {
                SerializedProperty old = from.FindProperty(name), now = to.FindProperty(its);
                if (old == null || now == null) return;
                fields.Add((name, its));
                if (now.propertyType == SerializedPropertyType.Float) now.floatValue = old.floatValue;
                else if (now.propertyType == SerializedPropertyType.Boolean) now.boolValue = old.boolValue;
                else now.longValue = old.longValue;
            }
            foreach (var name in Same) Copy(name, name);
            Copy("avoidancePriority", "m_AvoidancePriority"); // (which is the name of a property of the component's)
            to.ApplyModifiedPropertiesWithoutUndo();
            foreach (var (field, says) in Unitys)
            {
                if (from.FindProperty(field)?.boolValue == false) Debug.LogWarning($"Purr: {agent.name}'s {says}", made);
            }
            var blocking = RequiredBy(agent);
            using var going = PurrOverrides.Replacing(new[] { PurrOverrides.Of(agent, made, fields, blocking != null) });
            if (blocking != null)
            {
                if (undo) Undo.RecordObject(agent, "Make Simulated (PurrNavMeshAgent)");
                agent.enabled = false;
                Debug.LogWarning($"Purr: {agent.name}'s NavMeshAgent wasn't removed, because {blocking.GetType().Name} requires it. " +
                                 $"If {blocking.GetType().Name} is a simulated class, use `GetComponent<PurrNavMeshAgent>()` in it and remove the NavMeshAgent.", agent.gameObject);
                return made;
            }
            if (undo) Undo.DestroyObjectImmediate(agent);
            else UnityEngine.Object.DestroyImmediate(agent, true);
            return made;
        }

        // A component on the object that requires a NavMeshAgent beside it, which Unity won't remove it under
        static Component RequiredBy(NavMeshAgent agent)
        {
            foreach (var c in agent.GetComponents<Component>())
            {
                if (c == null || c == agent) continue;
                foreach (RequireComponent need in c.GetType().GetCustomAttributes(typeof(RequireComponent), true))
                {
                    foreach (var type in new[] { need.m_Type0, need.m_Type1, need.m_Type2 })
                    {
                        if (type != null && type.IsInstanceOfType(agent)) return c;
                    }
                }
            }
            return null;
        }
    }
}
#endif
