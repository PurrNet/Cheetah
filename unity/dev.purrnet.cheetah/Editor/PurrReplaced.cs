using System;
using System.Collections.Generic;
using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // The components of prefabs that Make Simulated put the package's in the place of (PurrOverrides): kept as scripts are
    // compiled between the command and the prefab's save, and for its Undo
    sealed class PurrReplaced : ScriptableSingleton<PurrReplaced>
    {
        /// <summary>One component of a prefab's, and the package's that took its place.</summary>
        [Serializable]
        internal sealed class Swap
        {
            public string prefab; // The prefab's guid
            public long old; // Unity's component, by its number in the prefab's file
            public long saved; // The package's, as the file has it; 0 while it doesn't
            public long now; // ...and as the others' changes were written for it; 0 while they weren't
            [SerializeField] Component made;
            public Component unitys; // Unity's, of a prefab changed as an asset: what was destroyed there Unity knows by it alone
            public string type; // Unity's type's name
            public bool idle; // Unity's stays beside it, turned off
            public string[] from, to; // The fields the package's took over, by both's names

            // The package's, null while it's undone. Redone, Unity makes it again: another of C#'s, known by the same number
            public Component Made
            {
                get
                {
                    if (made == null && !(made is null))
#if UNITY_6000_3_OR_NEWER // (an instance ID before)
                        made = EditorUtility.EntityIdToObject(made.GetEntityId()) as Component ?? made;
#else
                        made = EditorUtility.InstanceIDToObject(made.GetInstanceID()) as Component ?? made;
#endif
                    return made;
                }
                set => made = value;
            }

            // The package's field for one of Unity's, or a part of one (m_CenterOfMass.x); null for one it has none for
            internal string Its(string path)
            {
                for (var i = 0; i < from.Length; i++)
                {
                    if (path == from[i]) return to[i];
                    if (path.StartsWith(from[i] + ".", StringComparison.Ordinal)) return to[i] + path.Substring(from[i].Length);
                }
                return null;
            }

            // A change that would turn the one left idle on again, which is the package's alone now
            internal bool Moves(string path) => idle && (path == "m_Enabled" || path == "m_BodyType");
        }

        // A joint in an open scene that holds to a body that goes: the scene's own objects name each other, and Unity
        // forgets the name with the body. Written again for the package's, and for Unity's as it comes back
        [Serializable]
        internal sealed class Held
        {
            public string prefab;
            public GameObject on, to;
            public string joint, body; // Unity's types, by name
            public int index; // Which of its kind on the object
        }

        // A component taken off an instance in an open scene, which Unity forgets too as the prefab has it no more
        [Serializable]
        internal sealed class Off
        {
            public string prefab, source; // The prefab made simulated, and the instance's
            public GameObject root;
            public long number; // The component's, in the instance's prefab
        }

        public List<Off> off = new List<Off>();
        public List<Swap> swaps = new List<Swap>();
        public List<Held> held = new List<Held>();
    }
}
