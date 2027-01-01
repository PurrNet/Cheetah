#if PURR_UNITY_ANIMATION
using System;
using System.Collections.Generic;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // The copies of a controller's clips that each machine plays for what the match doesn't have (Runtime/CSharp/PurrLooks.cs):
    // each with the curves that the build's map lists and nothing else, so no bones, nothing of the match's and no events. They
    // are made in memory, in Play as a character first shows and for a player into its first scene (PurrPlayerBuild).
    static partial class PurrAnimators
    {
        [InitializeOnLoadMethod]
        static void MakesLooks() => PurrBuilt.MakeLooks = Made;

        // Those of this Play and the ones before it, each with what it's of: a build that changed none of it plays them on
        static readonly Dictionary<int, (string of, PurrLookClips clips)> made = new Dictionary<int, (string, PurrLookClips)>();

        static PurrLookClips Made(PurrUnityMap.Looks looks)
        {
            var of = JsonUtility.ToJson(looks) + LooksOf(looks);
            if (made.TryGetValue(looks.hash, out var had) && had.of == of && had.clips.Whole()) return had.clips;
            var clips = Copies(looks);
            if (clips == null) return null;
            foreach (var one in clips.clips) one.copy.hideFlags = HideFlags.HideAndDontSave; // (or opening a scene takes them away)
            made[looks.hash] = (of, clips);
            return clips;
        }

        // What they're made of, as the project has it
        internal static string LooksOf(PurrUnityMap.Looks looks)
        {
            var controller = Find<RuntimeAnimatorController>(AssetDatabase.GUIDToAssetPath(looks.controller), looks.controllerFile);
            return controller != null ? Dependencies(controller, AssetDatabase.GUIDToAssetPath(looks.avatar), out _) : "";
        }

        internal static PurrLookClips Copies(PurrUnityMap.Looks looks)
        {
            var controller = Find<RuntimeAnimatorController>(AssetDatabase.GUIDToAssetPath(looks.controller), looks.controllerFile);
            if (controller == null) return null;
            var overrides = new Dictionary<AnimationClip, AnimationClip>();
            var resolved = Resolve(controller, overrides);
            var copies = new PurrLookClips { hash = looks.hash };
            var sets = new Dictionary<(string path, string type, string property), int>();
            var switches = new HashSet<string>();
            foreach (var c in looks.curves)
            {
                sets[(c.path, c.type, c.property)] = c.set;
                if (looks.mixed) copies.sets = Math.Max(copies.sets, c.set + 1);
            }
            var clips = new HashSet<AnimationClip>();
            foreach (var clip in resolved.animationClips)
                if (clip != null) clips.Add(overrides.TryGetValue(clip, out var over) ? over : clip);
            var rows = new List<PurrLookClip>();
            AnimationClip empty = null; // Of a clip with none, which still takes its part of a blend
            foreach (var clip in clips)
            {
                var hash = Animator.StringToHash(ObjectName(clip));
                for (var set = 0; set < Math.Max(copies.sets, 1); set++)
                {
                    var copy = Copy(clip, set);
                    if (copy == null && !looks.mixed) copy = empty ??= new AnimationClip { name = "Empty", frameRate = 60 };
                    if (copy != null) rows.Add(new PurrLookClip { hash = hash, set = set, copy = copy });
                }
            }
            copies.clips = rows.ToArray();
            copies.switches = new List<string>(switches).ToArray();
            // Its layers as the match tells them: the controller's own, or a set each, and again for each layer that adds
            var additive = new List<bool>();
            foreach (var layer in resolved.layers)
            {
                var adds = additive.Count > 0 && layer.blendingMode == UnityEditor.Animations.AnimatorLayerBlendingMode.Additive;
                if (!looks.mixed) additive.Add(adds);
                else if (adds || additive.Count == 0)
                    for (var set = 0; set < copies.sets; set++) additive.Add(adds);
            }
            copies.additive = additive.ToArray();
            return copies;

            AnimationClip Copy(AnimationClip clip, int set)
            {
                var curves = new List<(EditorCurveBinding at, AnimationCurve curve)>();
                var swaps = new List<(EditorCurveBinding at, ObjectReferenceKeyframe[] keys)>();
                foreach (var b in AnimationUtility.GetCurveBindings(clip))
                    if (Listed(b, set) && AnimationUtility.GetEditorCurve(clip, b) is { } curve) curves.Add((b, curve));
                foreach (var b in AnimationUtility.GetObjectReferenceCurveBindings(clip))
                    if (Listed(b, set) && AnimationUtility.GetObjectReferenceCurve(clip, b) is { } keys) swaps.Add((b, keys));
#if UNITY_7000_0_OR_NEWER
                var steps = new List<EditorCurveBinding>();
                foreach (var b in Steps(clip))
                    if (Listed(b, set)) steps.Add(b);
#else
                var steps = swaps;
#endif
                if (curves.Count + swaps.Count + steps.Count == 0) return null;
                var copy = new AnimationClip { name = clip.name, frameRate = clip.frameRate };
#if UNITY_7000_0_OR_NEWER
                foreach (var b in steps) AnimationUtility.SetDiscreteCurve(copy, b, AnimationUtility.GetDiscreteCurve(clip, b));
#endif
                AnimationUtility.SetEditorCurves(copy, curves.ConvertAll(c => c.at).ToArray(), curves.ConvertAll(c => c.curve).ToArray());
                foreach (var (at, keys) in swaps) AnimationUtility.SetObjectReferenceCurve(copy, at, keys);
                AnimationUtility.SetAnimationClipSettings(copy, AnimationUtility.GetAnimationClipSettings(clip)); // Its length and whether it loops
                return copy;
            }

            bool Listed(EditorCurveBinding b, int set)
            {
                if (b.type == null || !sets.TryGetValue((b.path, TypeName(b.type), b.propertyName), out var of) || of != set) return false;
                if (b.type == typeof(GameObject) || (typeof(Renderer).IsAssignableFrom(b.type) && b.propertyName == "m_Enabled")) switches.Add(b.path);
                else if (!typeof(Renderer).IsAssignableFrom(b.type) && b.type != typeof(MeshFilter)) copies.always = true;
                return true;
            }
        }
    }
}
#endif
