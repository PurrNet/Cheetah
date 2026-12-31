// What scenarios of what isn't physics are made with: parents of each kind, clips, controllers and rigs
using System;
using System.Linq;
using UnityEditor;
using UnityEditor.Animations;
using UnityEngine;

namespace EngineAgainstMatch
{
    public abstract class CasesGame : Cases3D
    {
        protected override string Folder => "game";

        /// <summary>What a plain parent, an object of the scene with no script, does to what is under it.</summary>
        protected static readonly (string name, Vector3 at, Vector3 turned, Vector3 scale)[] Parents =
        {
            ("none", V(0, 0), V(0, 0), V(0, 0)), ("moved", V(2, 1, -3), V(0, 0), V(1, 1, 1)), ("turned", V(1, 0), V(0, 90, 0), V(1, 1, 1)), ("tilted", V(1, 0), V(30, 40, 50), V(1, 1, 1)),
            ("scaled", V(1, 0), V(0, 0), V(2, 2, 2)), ("mirrored", V(1, 0), V(0, 0), V(-1, 1, 1)), ("uneven", V(1, 0), V(0, 0), V(3, 1, 0.5f)), ("turned_uneven", V(1, 0), V(0, 30, 0), V(3, 1, 0.5f)),
        };

        /// <summary>The parent of that name, and null for "none".</summary>
        protected static GameObject Parent(string kind, string name = "Parent")
        {
            if (kind == "none") return null;
            var (_, at, turned, scale) = Parents.First(p => p.name == kind);
            var made = Thing(name, at, turned);
            made.transform.localScale = scale;
            return made;
        }

        // ---- Animations ----

        protected static AnimationCurve Line(float from, float to, float seconds) => AnimationCurve.Linear(0, from, seconds, to);

        /// <summary>A clip of curves, each of a path of the rig's and a member of its Transform's, saved.</summary>
        protected static AnimationClip Clip(string name, bool loops, params (string path, string member, AnimationCurve curve)[] curves) => Clip(name, loops, null, curves);

        protected static AnimationClip Clip(string name, bool loops, float[] steps, params (string path, string member, AnimationCurve curve)[] curves)
        {
            var clip = new AnimationClip { name = name, frameRate = 50 };
            foreach (var (path, member, curve) in curves) clip.SetCurve(path, member.StartsWith("m_") || member.StartsWith("local") ? typeof(Transform) : typeof(Animator), member, curve);
            var settings = AnimationUtility.GetAnimationClipSettings(clip);
            settings.loopTime = loops;
            AnimationUtility.SetAnimationClipSettings(clip, settings);
            Saved(clip, name, "anim");
            if (steps != null) AnimationUtility.SetAnimationEvents(clip, steps.Select(t => new AnimationEvent { time = t, functionName = "Stepped" }).ToArray());
            EditorUtility.SetDirty(clip);
            return clip;
        }

        /// <summary>The arm goes 1 m along x in `seconds`.</summary>
        protected static AnimationClip Slides(float seconds = 1, bool loops = true, params float[] steps) => Clip("Slides", loops, steps, ("Arm", "m_LocalPosition.x", Line(0, 1, seconds)));

        /// <summary>The arm goes 1 m up in `seconds`, and turns a quarter.</summary>
        protected static AnimationClip Lifts(float seconds = 1, bool loops = true, params float[] steps) => Clip("Lifts", loops, steps, ("Arm", "m_LocalPosition.y", Line(0, 1, seconds)), ("Arm", "localEulerAnglesRaw.z", Line(0, 90, seconds)));

        /// <summary>A controller with the parameters `Driver` sets: go, on, speed and side.</summary>
        protected static AnimatorController Controller()
        {
            var made = AnimatorController.CreateAnimatorControllerAtPath(Asset("Controller", "controller"));
            made.AddParameter("go", AnimatorControllerParameterType.Trigger);
            made.AddParameter("on", AnimatorControllerParameterType.Bool);
            made.AddParameter("speed", AnimatorControllerParameterType.Float);
            made.AddParameter("side", AnimatorControllerParameterType.Float);
            return made;
        }

        protected static AnimatorState State(AnimatorController of, string name, Motion motion, int layer = 0)
        {
            var state = of.layers[layer].stateMachine.AddState(name);
            state.motion = motion;
            return state;
        }

        /// <summary>Sets a transition: how long, whether in seconds, where the next begins, and at what of this one it goes (under 0: whenever).</summary>
        protected static AnimatorStateTransition To(AnimatorStateTransition way, float duration = 0.2f, bool seconds = true, float offset = 0, float exit = -1, string when = "go")
        {
            way.duration = duration;
            way.hasFixedDuration = seconds;
            way.offset = offset;
            way.hasExitTime = exit >= 0;
            way.exitTime = Mathf.Max(0, exit);
            if (when != null) way.AddCondition(AnimatorConditionMode.If, 0, when);
            return way;
        }

        /// <summary>An object with an arm and a hand on it, a rig of its own and a controller.</summary>
        protected static GameObject Animated(string name, RuntimeAnimatorController controller, Vector3 at = default, bool rootMotion = false, GameObject under = null)
        {
            var model = Rig(name + "Model");
            var path = Asset(name + "Model", "prefab");
            var avatar = AvatarBuilder.BuildGenericAvatar(model, "");
            avatar.name = name + "Avatar";
            Rigged(model, avatar, path);
            return Played(Rig(name), path, controller, at, rootMotion, under);
        }

        static GameObject Rig(string name)
        {
            var made = new GameObject(name);
            Thing("Hand", V(0, 1), default, Thing("Arm", default, default, made));
            return made;
        }

        protected static void Rigged(GameObject model, Avatar avatar, string path)
        {
            PrefabUtility.SaveAsPrefabAsset(model, path);
            UnityEngine.Object.DestroyImmediate(model);
            AssetDatabase.AddObjectToAsset(avatar, path);
            AssetDatabase.SaveAssets();
            AssetDatabase.ImportAsset(path);
        }

        protected static GameObject Played(GameObject made, string rig, RuntimeAnimatorController controller, Vector3 at, bool rootMotion, GameObject under)
        {
            if (under != null) made.transform.SetParent(under.transform, false);
            made.transform.localPosition = at;
            var animator = made.AddComponent<Animator>();
            animator.avatar = AssetDatabase.LoadAssetAtPath<Avatar>(rig);
            animator.runtimeAnimatorController = controller;
            animator.applyRootMotion = rootMotion;
            animator.cullingMode = AnimatorCullingMode.AlwaysAnimate;
            return made;
        }

        protected static GameObject Under(GameObject on, string path) => on.transform.Find(path).gameObject;
    }
}
