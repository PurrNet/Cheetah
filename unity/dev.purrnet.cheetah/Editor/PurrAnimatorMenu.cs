#if PURR_UNITY_ANIMATION
using System;
using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // "Make Simulated (PurrAnimator)": a right-click on an Animator's header in the Inspector. The match's animator is
    // the package's PurrAnimator, and Unity's own Animator is this machine's: this puts a PurrAnimator on the object
    // with the Animator's Controller, Avatar and Apply Root Motion, off where the Animator was, and removes the
    // Animator, as PurrBodies does a Rigidbody.
    static class PurrAnimatorMenu
    {
        const string Menu = "CONTEXT/Animator/Make Simulated (PurrAnimator)";

        // The package's component: the editor's assembly is built without the game's API, which has it where the
        // project has Unity's animation module
        static Type Twin => Type.GetType("PurrNet.Cheetah.PurrAnimator, PurrNet.Cheetah.Api");

        [MenuItem(Menu)]
        static void MakeThis(MenuCommand command)
        {
            if (command.context is Animator animator && animator != null) MakeSimulated(animator, true);
        }

        [MenuItem(Menu, true)]
        static bool CanMakeThis(MenuCommand command) =>
            command.context is Animator animator && animator != null && Twin != null && !animator.TryGetComponent(Twin, out _);

        /// <summary>
        /// The object's PurrAnimator, with the Animator's Controller, Avatar and Apply Root Motion, off where the Animator
        /// was, and the Animator removed; one that another component requires stays, turned off, and that is said, as is an
        /// Update Mode the match hasn't.
        /// </summary>
        internal static Component MakeSimulated(Animator animator, bool undo)
        {
            var twin = Twin;
            if (animator == null || twin == null) return null;
            var made = animator.TryGetComponent(twin, out var had) ? had : undo ? Undo.AddComponent(animator.gameObject, twin) : animator.gameObject.AddComponent(twin);
            var from = new SerializedObject(animator);
            var to = new SerializedObject(made);
            to.FindProperty("m_Controller").objectReferenceValue = from.FindProperty("m_Controller").objectReferenceValue;
            to.FindProperty("m_Avatar").objectReferenceValue = from.FindProperty("m_Avatar").objectReferenceValue;
            to.FindProperty("m_ApplyRootMotion").boolValue = from.FindProperty("m_ApplyRootMotion").boolValue;
            to.FindProperty("m_Enabled").boolValue = from.FindProperty("m_Enabled").boolValue;
            to.ApplyModifiedPropertiesWithoutUndo();
            if (animator.updateMode == AnimatorUpdateMode.UnscaledTime)
                Debug.LogWarning($"Purr: {animator.name}'s Animator had Update Mode set to Unscaled Time, which the match has no equal of. " +
                                 "Keep Unity's Animator on what plays while the match is paused.", animator.gameObject);
            var blocking = RequiredBy(animator);
            var fields = new[] { ("m_Controller", "m_Controller"), ("m_Avatar", "m_Avatar"), ("m_ApplyRootMotion", "m_ApplyRootMotion"), ("m_Enabled", "m_Enabled") };
            using var going = PurrOverrides.Replacing(new[] { PurrOverrides.Of(animator, made, fields, blocking != null) });
            if (blocking != null)
            {
                if (undo) Undo.RecordObject(animator, "Make Simulated (PurrAnimator)");
                animator.enabled = false;
                Debug.LogWarning($"Purr: {animator.name}'s Animator wasn't removed, because {blocking.GetType().Name} requires it. " +
                                 $"If {blocking.GetType().Name} is a simulated class, use `GetComponent<PurrAnimator>()` in it and remove the Animator.", animator.gameObject);
                return made;
            }
            if (undo) Undo.DestroyObjectImmediate(animator);
            else UnityEngine.Object.DestroyImmediate(animator, true);
            return made;
        }

        // A component on the object that requires an Animator beside it, which Unity won't remove it under
        static Component RequiredBy(Animator animator)
        {
            foreach (var c in animator.GetComponents<Component>())
            {
                if (c == null || c == animator) continue;
                foreach (RequireComponent need in c.GetType().GetCustomAttributes(typeof(RequireComponent), true))
                {
                    foreach (var type in new[] { need.m_Type0, need.m_Type1, need.m_Type2 })
                    {
                        if (type != null && type.IsInstanceOfType(animator)) return c;
                    }
                }
            }
            return null;
        }
    }
}
#endif
