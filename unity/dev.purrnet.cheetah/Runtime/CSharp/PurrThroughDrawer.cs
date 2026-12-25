// The Inspector's field for a simulated class's field typed by an interface (`public IHittable mark;`), which Unity
// doesn't save. The post-processor gives the class a field Unity does save the object in (`<mark>k__BackingField`, of
// SimulatedIdentity, marked [IdentityThrough(typeof(IHittable))]: IdentityWeaver.Save), which the bake reads the
// entity from. Here it is shown under the interface field's own name, and takes only an object one of whose simulated
// classes implements the interface: a GameObject dragged onto it is that class on it, and anything else is refused,
// as Unity refuses an object of another class on a field typed by a class.
//
// In this assembly, under UNITY_EDITOR, because it is the one that references both the API (the attribute) and
// Unity's: the editor's own assembly is in a namespace the API's names would hide Unity's in.

#if UNITY_EDITOR
using System;
using UnityEditor;

// This namespace is inside PurrNet.Cheetah, so Unity's Object and GameObject are named in full

namespace PurrNet.Cheetah.Unity
{
    [CustomPropertyDrawer(typeof(IdentityThroughAttribute))]
    internal sealed class PurrThroughDrawer : PropertyDrawer
    {
        const string Saved = ">k__BackingField";

        public override void OnGUI(UnityEngine.Rect position, SerializedProperty property, UnityEngine.GUIContent label)
        {
            var face = ((IdentityThroughAttribute)attribute).Interface;
            if (property.propertyType != SerializedPropertyType.ObjectReference || face == null)
            {
                EditorGUI.PropertyField(position, property, label, true);
                return;
            }
            // The interface field's own name, where Unity says the saved field's ("<mark>k__BackingField" is "Mark"
            // in Unity 6000.0, and said here whatever a version does): an element of a list keeps Unity's "Element 0"
            var name = property.name;
            if (name.StartsWith("<", StringComparison.Ordinal) && name.EndsWith(Saved, StringComparison.Ordinal))
                label = new UnityEngine.GUIContent(ObjectNames.NicifyVariableName(name.Substring(1, name.Length - 1 - Saved.Length)), label.tooltip);
            label = EditorGUI.BeginProperty(position, label, property);
            EditorGUI.BeginChangeCheck();
            var picked = EditorGUI.ObjectField(position, label, property.objectReferenceValue, typeof(UnityEngine.Object), true);
            if (EditorGUI.EndChangeCheck())
                property.objectReferenceValue = Accept(picked, face);
            EditorGUI.EndProperty();
        }

        // What the field takes of an object picked or dragged onto it: the simulated class on it that implements `face`
        // (a GameObject's, a component's object's), and null for an object with none, which leaves the field empty
        internal static SimulatedIdentity Accept(UnityEngine.Object picked, Type face)
        {
            if (picked is SimulatedIdentity identity && face.IsInstanceOfType(identity))
                return identity;
            var on = picked is UnityEngine.GameObject body ? body : picked is UnityEngine.Component part ? part.gameObject : null;
            if (on == null)
                return null;
            foreach (var found in on.GetComponents<SimulatedIdentity>())
            {
                if (face.IsInstanceOfType(found))
                    return found;
            }
            return null;
        }
    }
}
#endif
