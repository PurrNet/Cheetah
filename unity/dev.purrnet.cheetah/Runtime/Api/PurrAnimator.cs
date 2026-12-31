// The simulation's animator on a GameObject: what Unity's Animator is to Unity, for the match's. An object with one is
// an entity whose AnimatorController the match plays (the Animator package's Animated, which purr unity bakes from this
// component's fields and the controller the editor exports): its states, transitions, parameters, layers and clip
// events are the match's, rolled back and hashed, the same on every machine. On screen the object's bones show the
// match's pose. Its members are Unity's Animator's, under the same names: simulated code reaches it as
// `GetComponent<PurrAnimator>()`, lowered to the package's calls. Plain C# reads the match's animator through it as the
// frame has it; what it writes while the match has the animator changes nothing of the match and is said once a
// member, as PurrRigidbody's are.
//
// purr finds it by its script's GUID (this file's .meta: PURR_ANIMATOR_GUID in compiler/cli/unity_assets.h), and reads
// its fields by the names Unity's Animator saves its own under, which is why they are spelled so.

#if PURR_UNITY_ANIMATION
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using UnityEngine;

namespace PurrNet.Cheetah
{
    [DisallowMultipleComponent]
    [AddComponentMenu("PurrNet Cheetah/Purr Animator")]
    public sealed class PurrAnimator : MonoBehaviour
    {
        [SerializeField] RuntimeAnimatorController m_Controller;
        [SerializeField] Avatar m_Avatar;
        [SerializeField] bool m_ApplyRootMotion;

        // The PurrAnimators enabled, which the runner shows the match's pose on each frame (PurrAnimatorsShown)
        internal static readonly List<PurrAnimator> Enabled = new List<PurrAnimator>();
        internal static Action<PurrAnimator> OnDisabled;

        // What the runner keeps of showing the pose: the bones by the match's order, the names they were found by,
        // the last pose bits written to each bone (10 uints: pos, rot, scale), and any PurrEntity on a bone
        [NonSerialized] internal Transform[] Bones;
        [NonSerialized] internal object BonesOf;
        [NonSerialized] internal int BonesController;
        [NonSerialized] internal uint[] PoseBits;
        [NonSerialized] internal bool PosePrimed;
        [NonSerialized] internal object BoneEntities;
        [NonSerialized] internal Component Entity; // Its PurrEntity, kept once found

        // Cached bone indices for view-side IK setters, invalidated when Bones changes
        [NonSerialized] int[] limbIndex;
        [NonSerialized] Transform[] limbIndexOf;
        [NonSerialized] Dictionary<string, int> pathIndex;
        [NonSerialized] Transform[] pathIndexOf;

        // What the match plays of it as the frame has it, filled once a frame where plain C# reads it
        [NonSerialized] readonly IdentityAnimated read = new IdentityAnimated();

        // The Transform of each HumanBodyBones, by the avatar's human map: found once an avatar
        [NonSerialized] Transform[] human;
        [NonSerialized] Avatar humanOf;

        void OnEnable() => Enabled.Add(this);

        void OnDisable()
        {
            Enabled.Remove(this);
            PosePrimed = false;
            OnDisabled?.Invoke(this);
            if (Aimed)
            {
                Aimless();
                Aiming.Remove(this);
            }
        }

        // The match's animator of this object, where it shows an entity of the running game
        bool Shown(out IdentityAnimated a)
        {
            a = read;
            var host = IdentityHost.Current;
            return host != null && host.Animated(this, read);
        }

        // Whether the match has this object's animator, which a write of `member` from plain C# leaves as it is: said
        // once a member, each game (PurrKept)
        bool Kept(string member, bool call) => PurrKept.Kept(this, "PurrAnimator", member, call, "the match's animator plays");

        public RuntimeAnimatorController runtimeAnimatorController { get => m_Controller; set { if (!Kept("runtimeAnimatorController", false)) m_Controller = value; } }
        public Avatar avatar { get => m_Avatar; set { if (!Kept("avatar", false)) m_Avatar = value; } }
        public bool applyRootMotion { get => Shown(out var a) ? a.ApplyRootMotion : m_ApplyRootMotion; set { if (!Kept("applyRootMotion", false)) m_ApplyRootMotion = value; } }
        public bool isHuman => m_Avatar != null && m_Avatar.isHuman;
        public bool hasRootMotion => Shown(out var a) && a.ApplyRootMotion;
        public bool isInitialized => Shown(out _);
        public float speed { get => Shown(out var a) ? a.Speed : 1; set => Kept("speed", false); }
        public int layerCount => Shown(out var a) ? a.LayerCount : 0;
        public int parameterCount => Shown(out var a) ? a.ParameterCount : 0;

        // This tick's root motion, as the match moved it. Unity's is in the world, by the turns and by the scales of the object
        // and of all above it, each multiplied by itself (the Animator package's RootApart)
        public Vector3 deltaPosition
        {
            get
            {
                if (!Shown(out var a)) return default;
                var moved = a.RootPosition;
                var turn = Quaternion.identity;
                for (var t = transform; t != null; t = t.parent)
                {
                    moved = Vector3.Scale(t.localScale, moved);
                    turn = t.localRotation * turn;
                }
                return turn * moved;
            }
        }

        // ...and Unity's turn is in the object's own axes: transform.rotation *= anim.deltaRotation
        public Quaternion deltaRotation => Shown(out var a) ? a.RootRotation : Quaternion.identity;

        public static int StringToHash(string name) => Animator.StringToHash(name);

        float Value(int id) => Shown(out var a) ? a.Value(id) : 0;

        public float GetFloat(string name) => Value(Animator.StringToHash(name));
        public float GetFloat(int id) => Value(id);
        public bool GetBool(string name) => Value(Animator.StringToHash(name)) != 0;
        public bool GetBool(int id) => Value(id) != 0;
        public int GetInteger(string name) => (int)Value(Animator.StringToHash(name));
        public int GetInteger(int id) => (int)Value(id);

        public void SetFloat(string name, float value) => Kept("SetFloat", true);
        public void SetFloat(int id, float value) => Kept("SetFloat", true);
        public void SetFloat(string name, float value, float dampTime, float deltaTime) => Kept("SetFloat", true);
        public void SetFloat(int id, float value, float dampTime, float deltaTime) => Kept("SetFloat", true);
        public void SetBool(string name, bool value) => Kept("SetBool", true);
        public void SetBool(int id, bool value) => Kept("SetBool", true);
        public void SetInteger(string name, int value) => Kept("SetInteger", true);
        public void SetInteger(int id, int value) => Kept("SetInteger", true);
        public void SetTrigger(string name) => Kept("SetTrigger", true);
        public void SetTrigger(int id) => Kept("SetTrigger", true);
        public void ResetTrigger(string name) => Kept("ResetTrigger", true);
        public void ResetTrigger(int id) => Kept("ResetTrigger", true);

        public string GetLayerName(int layerIndex) => Shown(out var a) && (uint)layerIndex < (uint)a.LayerCount ? a.LayerNames[layerIndex] : null;

        public int GetLayerIndex(string layerName)
        {
            if (!Shown(out var a)) return -1;
            for (var i = 0; i < a.LayerCount; i++)
            {
                if (a.LayerNames[i] == layerName) return i;
            }
            return -1;
        }

        public float GetLayerWeight(int layerIndex)
        {
            if (layerIndex == 0) return 1;
            return Shown(out var a) && (uint)layerIndex < (uint)a.LayerCount ? a.Weights[layerIndex] : 0;
        }

        public void SetLayerWeight(int layerIndex, float weight) => Kept("SetLayerWeight", true);

        public AnimatorStateInfo GetCurrentAnimatorStateInfo(int layerIndex) => Shown(out var a) && (uint)layerIndex < (uint)a.LayerCount ? a.Current[layerIndex] : default;
        public AnimatorStateInfo GetNextAnimatorStateInfo(int layerIndex) => Shown(out var a) && (uint)layerIndex < (uint)a.LayerCount ? a.Next[layerIndex] : default;
        public AnimatorTransitionInfo GetAnimatorTransitionInfo(int layerIndex) => Shown(out var a) && (uint)layerIndex < (uint)a.LayerCount ? a.Transitions[layerIndex] : default;
        public bool IsInTransition(int layerIndex) => Shown(out var a) && (uint)layerIndex < (uint)a.LayerCount && a.InTransition[layerIndex];

        public bool HasState(int layerIndex, int stateID)
        {
            if (!Shown(out var a)) return false;
            for (var i = 0; i < a.StateCount; i++)
            {
                if (a.StateLayers[i] == layerIndex && (a.StateHashes[i] == stateID || a.StatePaths[i] == stateID)) return true;
            }
            return false;
        }

        // A bone's Transform: in simulated code its position and rotation are the match's pose's, in the world
        public Transform GetBoneTransform(HumanBodyBones humanBoneId)
        {
            var at = (int)humanBoneId;
            if (m_Avatar == null || !m_Avatar.isHuman || at < 0 || at >= (int)HumanBodyBones.LastBone) return null;
            if (human == null || humanOf != m_Avatar)
            {
                // By the avatar's human map: each human bone's Transform by its name, under this object
                humanOf = m_Avatar;
                human = new Transform[(int)HumanBodyBones.LastBone];
                var names = HumanTrait.BoneName;
                foreach (var h in m_Avatar.humanDescription.human)
                {
                    var which = Array.IndexOf(names, h.humanName);
                    if (which >= 0 && which < human.Length) human[which] = Named(transform, h.boneName);
                }
            }
            return human[at];
        }

        static Transform Named(Transform under, string name)
        {
            for (var i = 0; i < under.childCount; i++)
            {
                var c = under.GetChild(i);
                if (c.name == name) return c;
                var found = Named(c, name);
                if (found != null) return found;
            }
            return null;
        }

        public void Play(string stateName, int layer = -1, float normalizedTime = float.NegativeInfinity) => Kept("Play", true);
        public void Play(int stateNameHash, int layer = -1, float normalizedTime = float.NegativeInfinity) => Kept("Play", true);
        public void PlayInFixedTime(string stateName, int layer = -1, float fixedTime = float.NegativeInfinity) => Kept("PlayInFixedTime", true);
        public void PlayInFixedTime(int stateNameHash, int layer = -1, float fixedTime = float.NegativeInfinity) => Kept("PlayInFixedTime", true);
        public void CrossFade(string stateName, float normalizedTransitionDuration, int layer = -1, float normalizedTimeOffset = float.NegativeInfinity, float normalizedTransitionTime = 0f) => Kept("CrossFade", true);
        public void CrossFade(int stateHashName, float normalizedTransitionDuration, int layer = -1, float normalizedTimeOffset = 0f, float normalizedTransitionTime = 0f) => Kept("CrossFade", true);
        public void CrossFadeInFixedTime(string stateName, float fixedTransitionDuration, int layer = -1, float fixedTimeOffset = 0f, float normalizedTransitionTime = 0f) => Kept("CrossFadeInFixedTime", true);
        public void CrossFadeInFixedTime(int stateHashName, float fixedTransitionDuration, int layer = -1, float fixedTimeOffset = 0f, float normalizedTransitionTime = 0f) => Kept("CrossFadeInFixedTime", true);
        public void Rebind() => Kept("Rebind", true);

        // IK goals, in the world as Unity's. In simulated code a [Simulate] method's are the match's, solved on the pose
        // the tick's code, the bones' colliders and the screen read. In plain C# ([View] methods, a MonoBehaviour's
        // Update) they're this machine's for the frame: the Animator package solves them on the pose shown once the
        // frame's views ran, the same frame (PurrAnimatorsShown.Late), and lets go of them; the match's pose, what its
        // code reads and its hash are as they were. A humanoid's limb by its AvatarIKGoal, any rig's by its end bone's
        // path from this object ("Root/Leg/Foot").
        public void SetIKPosition(AvatarIKGoal goal, Vector3 goalPosition) { if (Goal(Limb((int)goal), out var g)) g.Position = transform.InverseTransformPoint(goalPosition); }
        public void SetIKPosition(string bonePath, Vector3 goalPosition) { if (Goal(Path(bonePath), out var g)) g.Position = transform.InverseTransformPoint(goalPosition); }
        public void SetIKPositionWeight(AvatarIKGoal goal, float value) { if (Goal(Limb((int)goal), out var g)) g.PositionWeight = value; }
        public void SetIKPositionWeight(string bonePath, float value) { if (Goal(Path(bonePath), out var g)) g.PositionWeight = value; }
        public void SetIKRotation(AvatarIKGoal goal, Quaternion goalRotation) { if (Goal(Limb((int)goal), out var g)) g.Rotation = Quaternion.Inverse(transform.rotation) * goalRotation; }
        public void SetIKRotation(string bonePath, Quaternion goalRotation) { if (Goal(Path(bonePath), out var g)) g.Rotation = Quaternion.Inverse(transform.rotation) * goalRotation; }
        public void SetIKRotationWeight(AvatarIKGoal goal, float value) { if (Goal(Limb((int)goal), out var g)) g.RotationWeight = value; }
        public void SetIKRotationWeight(string bonePath, float value) { if (Goal(Path(bonePath), out var g)) g.RotationWeight = value; }
        public void SetIKHintPosition(AvatarIKHint hint, Vector3 hintPosition) { if (Goal(Limb((int)hint), out var g)) g.Hint = transform.InverseTransformPoint(hintPosition); }
        public void SetIKHintPositionWeight(AvatarIKHint hint, float value) { if (Goal(Limb((int)hint), out var g)) g.HintWeight = value; }
        public void SetLookAtPosition(Vector3 lookAtPosition) { if (Looks()) Look.Position = transform.InverseTransformPoint(lookAtPosition); }
        public void SetLookAtWeight(float weight) => LookWeights(weight, 0, 1, 0, 0.5f);
        public void SetLookAtWeight(float weight, float bodyWeight) => LookWeights(weight, bodyWeight, 1, 0, 0.5f);
        public void SetLookAtWeight(float weight, float bodyWeight, float headWeight) => LookWeights(weight, bodyWeight, headWeight, 0, 0.5f);
        public void SetLookAtWeight(float weight, float bodyWeight, float headWeight, float eyesWeight) => LookWeights(weight, bodyWeight, headWeight, eyesWeight, 0.5f);
        public void SetLookAtWeight(float weight, float bodyWeight, float headWeight, float eyesWeight, float clampWeight) => LookWeights(weight, bodyWeight, headWeight, eyesWeight, clampWeight);

        // This frame's goals, as the package's IKGoal and LookAt have them, in this object's space: kept from frame to
        // frame, so a frame's setting allocates nothing once there's room for its goals
        internal sealed class ViewGoal
        {
            internal int Bone;
            internal Vector3 Position, Hint;
            internal Quaternion Rotation;
            internal float PositionWeight, RotationWeight, HintWeight;
        }

        internal sealed class ViewLook
        {
            internal Vector3 Position;
            internal float Weight, BodyWeight, HeadWeight = 1, EyesWeight, ClampWeight = 0.5f;
        }

        // The PurrAnimators a frame's plain C# set goals of, which PurrAnimatorsShown.Late gives the game once the views ran
        internal static readonly List<PurrAnimator> Aiming = new List<PurrAnimator>();
        [NonSerialized] internal ViewGoal[] Goals = Array.Empty<ViewGoal>();
        [NonSerialized] internal int GoalCount;
        [NonSerialized] internal readonly ViewLook Look = new ViewLook();
        [NonSerialized] internal bool Looking, Aimed;

        // Where the frame's bones (the match's order, as the runner shows them) have the end of a humanoid's limb, by
        // AvatarIKGoal's or AvatarIKHint's place: LeftFoot, RightFoot, LeftHand, RightHand; -1 for none
        int Limb(int limb)
        {
            if ((uint)limb > 3u || Bones == null) return -1;
            if (limbIndex == null || !ReferenceEquals(limbIndexOf, Bones) || humanOf != m_Avatar)
            {
                limbIndexOf = Bones;
                limbIndex ??= new int[4];
                for (var i = 0; i < 4; i++)
                {
                    var h = GetBoneTransform(i == 0 ? HumanBodyBones.LeftFoot : i == 1 ? HumanBodyBones.RightFoot : i == 2 ? HumanBodyBones.LeftHand : HumanBodyBones.RightHand);
                    limbIndex[i] = h != null ? Array.IndexOf(Bones, h) : -1;
                }
            }
            return limbIndex[limb];
        }

        // ...and the bone at a path from this object
        int Path(string bonePath)
        {
            if (string.IsNullOrEmpty(bonePath) || Bones == null) return -1;
            if (pathIndex == null || !ReferenceEquals(pathIndexOf, Bones))
            {
                pathIndexOf = Bones;
                pathIndex ??= new Dictionary<string, int>();
                pathIndex.Clear();
            }
            if (!pathIndex.TryGetValue(bonePath, out var index))
            {
                var bone = transform.Find(bonePath);
                index = bone != null ? Array.IndexOf(Bones, bone) : -1;
                pathIndex[bonePath] = index;
            }
            return index;
        }

        // The frame's goal of the bone `bone`, made where there's none (false for no bone the frame shows)
        bool Goal(int bone, out ViewGoal goal)
        {
            goal = null;
            if (bone < 0) return false;
            for (var i = 0; i < GoalCount; i++)
            {
                if (Goals[i].Bone != bone) continue;
                goal = Goals[i];
                return true;
            }
            if (GoalCount == Goals.Length) Array.Resize(ref Goals, System.Math.Max(4, GoalCount * 2));
            goal = Goals[GoalCount] ??= new ViewGoal();
            goal.Bone = bone;
            goal.Position = goal.Hint = default;
            goal.Rotation = Quaternion.identity;
            goal.PositionWeight = goal.RotationWeight = goal.HintWeight = 0;
            GoalCount++;
            Aim();
            return true;
        }

        // The frame's look, as the package's LookAt starts (false where the frame shows no bones of this object)
        bool Looks()
        {
            if (Bones == null) return false;
            if (!Looking)
            {
                Looking = true;
                Look.Position = default;
                Look.Weight = Look.BodyWeight = Look.EyesWeight = 0;
                Look.HeadWeight = 1;
                Look.ClampWeight = 0.5f;
                Aim();
            }
            return true;
        }

        void LookWeights(float weight, float body, float head, float eyes, float clamp)
        {
            if (!Looks()) return;
            Look.Weight = weight;
            Look.BodyWeight = body;
            Look.HeadWeight = head;
            Look.EyesWeight = eyes;
            Look.ClampWeight = clamp;
        }

        void Aim()
        {
            if (Aimed) return;
            Aimed = true;
            Aiming.Add(this);
        }

        // The frame's goals given to the game, or let go of where they couldn't be: none from here
        internal void Aimless()
        {
            GoalCount = 0;
            Looking = Aimed = false;
        }
    }

    // What the match plays of a PurrAnimator's object as the frame has it, as plain C# reads it (IdentityHost.Animated):
    // the Animator package's Animated and what its view works out on this machine (animator.purr's Show), in Unity's
    // types. Filled once a frame and kept.
    internal sealed class IdentityAnimated
    {
        internal object Runner; // What it was filled from: the runner, its packet and the entity's place
        internal int Serial = -1, Row = -1;
        internal float Speed = 1;
        internal bool ApplyRootMotion;
        internal Vector3 RootPosition;
        internal Quaternion RootRotation = Quaternion.identity;
        internal int ParameterCount, LayerCount, StateCount;
        internal float[] Values = Array.Empty<float>();
        internal int[] ParameterHashes = Array.Empty<int>();
        internal float[] Weights = Array.Empty<float>();
        internal string[] LayerNames = Array.Empty<string>();
        internal AnimatorStateInfo[] Current = Array.Empty<AnimatorStateInfo>(), Next = Array.Empty<AnimatorStateInfo>();
        internal AnimatorTransitionInfo[] Transitions = Array.Empty<AnimatorTransitionInfo>();
        internal bool[] InTransition = Array.Empty<bool>();
        internal int[] StateHashes = Array.Empty<int>(), StatePaths = Array.Empty<int>(), StateLayers = Array.Empty<int>();

        // A parameter's value by its name's hash
        internal float Value(int hash)
        {
            for (var i = 0; i < ParameterCount; i++)
            {
                if (ParameterHashes[i] == hash) return i < Values.Length ? Values[i] : 0;
            }
            return 0;
        }

        internal void Room(int parameters, int layers, int states)
        {
            ParameterCount = parameters;
            LayerCount = layers;
            StateCount = states;
            if (Values.Length < parameters) Values = new float[parameters];
            if (ParameterHashes.Length < parameters) ParameterHashes = new int[parameters];
            if (Weights.Length < layers)
            {
                Weights = new float[layers];
                LayerNames = new string[layers];
                Current = new AnimatorStateInfo[layers];
                Next = new AnimatorStateInfo[layers];
                Transitions = new AnimatorTransitionInfo[layers];
                InTransition = new bool[layers];
            }
            if (StateHashes.Length < states)
            {
                StateHashes = new int[states];
                StatePaths = new int[states];
                StateLayers = new int[states];
            }
        }

        // animator.purr's StateInfo as Unity's: its fields in Unity's order, laid over Unity's struct
        internal static AnimatorStateInfo State(int fullPathHash, int shortNameHash, int tagHash, float normalizedTime, float length,
            float speed, float speedMultiplier, bool loop)
        {
            var o = new StateOverlay
            {
                mine = new StateBits
                {
                    name = shortNameHash, path = fullPathHash, fullPath = fullPathHash, normalizedTime = normalizedTime,
                    length = length, speed = speed, speedMultiplier = speedMultiplier, tag = tagHash, loop = loop ? 1 : 0,
                },
            };
            return o.unitys;
        }

        // ...and its TransitionInfo: a duration in seconds, its name's hash the user's name's
        internal static AnimatorTransitionInfo Transition(int nameHash, float duration, float normalizedTime, bool anyState)
        {
            var o = new TransitionOverlay
            {
                mine = new TransitionBits
                {
                    userName = nameHash, hasFixedDuration = true, duration = duration, normalizedTime = normalizedTime, anyState = anyState,
                },
            };
            return o.unitys;
        }
    }

    // Unity's AnimatorStateInfo's fields, in its order (UnityCsReference, Animation/ScriptBindings/Animator.bindings.cs):
    // laid over it, as Unity's own struct has no constructor (AnimatorTests holds the two alike)
    [StructLayout(LayoutKind.Sequential)]
    internal struct StateBits
    {
        internal int name, path, fullPath;
        internal float normalizedTime, length, speed, speedMultiplier;
        internal int tag, loop;
    }

    [StructLayout(LayoutKind.Explicit)]
    internal struct StateOverlay
    {
        [FieldOffset(0)] internal StateBits mine;
        [FieldOffset(0)] internal AnimatorStateInfo unitys;
    }

    // ...and AnimatorTransitionInfo's
    [StructLayout(LayoutKind.Sequential)]
    internal struct TransitionBits
    {
        internal int fullPath, userName, name;
        internal bool hasFixedDuration;
        internal float duration, normalizedTime;
        internal bool anyState;
        internal int transitionType;
    }

    [StructLayout(LayoutKind.Explicit)]
    internal struct TransitionOverlay
    {
        [FieldOffset(0)] internal TransitionBits mine;
        [FieldOffset(0)] internal AnimatorTransitionInfo unitys;
    }

    public static partial class Identities
    {
        /// <summary>
        /// This animator as it was at the start of the tick: <c>speed = target.Previous().GetFloat("Speed");</c>. Reading
        /// it doesn't wait for the methods of the tick that change the animator, and it can't be changed.
        /// </summary>
        public static PurrAnimator Previous(this PurrAnimator animator) => throw PlainCSharp.Simulated("PurrAnimator.Previous");
    }
}
#endif
