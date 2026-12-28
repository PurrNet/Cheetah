using System.Text;
using Godot;

namespace PurrNet.Cheetah
{
    /// <summary>A layer's current or next state on a <see cref="PurrAnimator"/>.</summary>
    public struct AnimatorStateInfo
    {
        public int fullPathHash { get; }
        public int nameHash => fullPathHash;
        public int shortNameHash { get; }
        public float normalizedTime { get; }
        public float length { get; }
        public float speed { get; }
        public float speedMultiplier { get; }
        public int tagHash { get; }
        public bool loop { get; }

        // From animator.purr's StateInfo as the match shows it, empty for none
        internal AnimatorStateInfo(Godot.Collections.Dictionary s) : this()
        {
            if (s.Count == 0) return;
            fullPathHash = s["fullPathHash"].AsInt32();
            shortNameHash = s["shortNameHash"].AsInt32();
            normalizedTime = s["normalizedTime"].AsSingle();
            length = s["length"].AsSingle();
            speed = s["speed"].AsSingle();
            speedMultiplier = s["speedMultiplier"].AsSingle();
            tagHash = s["tagHash"].AsInt32();
            loop = s["loop"].AsBool();
        }

        public bool IsName(string name)
        {
            int h = PurrAnimator.StringToHash(name);
            return shortNameHash == h || fullPathHash == h;
        }

        public bool IsTag(string tag) => tagHash == PurrAnimator.StringToHash(tag);
    }

    /// <summary>An active transition on a <see cref="PurrAnimator"/>.</summary>
    public struct AnimatorTransitionInfo
    {
        public int userNameHash { get; }
        public float normalizedTime { get; }
        /// <summary>How long it takes, in seconds.</summary>
        public float duration { get; }
        public bool anyState { get; }

        internal AnimatorTransitionInfo(Godot.Collections.Dictionary t) : this()
        {
            if (t.Count == 0) return;
            userNameHash = t["nameHash"].AsInt32();
            normalizedTime = t["normalizedTime"].AsSingle();
            duration = t["duration"].AsSingle();
            anyState = t["anyState"].AsBool();
        }

        public bool IsUserName(string name) => userNameHash == PurrAnimator.StringToHash(name);
    }

    /// <summary>
    /// The match's animator, the same on every machine.
    /// In simulated code, take it as a parameter (<c>[Simulate] void Drive(PurrAnimator anim)</c>)
    /// or use <c>GetComponent&lt;PurrAnimator&gt;()</c>. This machine's own code (<c>_Process</c>, a <c>[View]</c>) reads what
    /// the match shows this frame. What it would change (<c>SetFloat</c>, <c>Play</c>, <c>speed</c>) stays as the match has
    /// it, with an error that says so.
    /// </summary>
    [Icon("res://addons/purr/icons/PurrAnimator.svg")]
    public partial class PurrAnimator : Node
    {
        /// <summary>The <see cref="Godot.AnimationTree"/> to use. It needs an <see cref="Godot.AnimationNodeStateMachine"/>. Leave it empty to use a child or sibling <see cref="Godot.AnimationTree"/>.</summary>
        [Export] public NodePath AnimationTree { get; set; }
        [Export] public bool applyRootMotion
        {
            get => Shown()?.Call(Names.RootMotion, this, ownRootMotion).AsBool() ?? ownRootMotion;
            set { if (!Kept("set applyRootMotion")) ownRootMotion = value; }
        }
        [Export] public float speed
        {
            // One `return` of a field, whose initializer Godot's generator takes as the property's default: the
            // Inspector's and, for a node that leaves it, the build's
            get { shownSpeed = Shown()?.Call(Names.Speed, this, ownSpeed).AsSingle() ?? ownSpeed; return shownSpeed; }
            set { if (!Kept("set speed")) ownSpeed = value; }
        }
        /// <summary>Parameters to treat as triggers, which reset when a transition uses them. Parameters passed to <see cref="SetTrigger(string)"/> are added automatically.</summary>
        [Export] public string[] Triggers { get; set; }
        /// <summary>Maps BlendSpace1D/BlendSpace2D states to parameters, e.g. "State=param" or "State=paramX,paramY".</summary>
        [Export] public string[] BlendParameters { get; set; }
        /// <summary>Whether the match shows this node, with its animator.</summary>
        public bool isInitialized => Shown()?.Call(Names.Shows, this).AsBool() ?? false;
        public int layerCount => Shown()?.Call(Names.Layers, this).AsInt32() ?? 0;
        public int parameterCount => Shown()?.Call(Names.Parameters, this).AsInt32() ?? 0;

        bool ownRootMotion;
        float ownSpeed = 1f, shownSpeed = 1f;

        // The names of runtime/animator_shown.gd's functions
        static class Names
        {
            internal static readonly NodePath Runner = "/root/Purr";
            internal static readonly StringName Animators = "_animators", Shows = "shows", Speed = "speed", RootMotion = "root_motion",
                Parameters = "parameters", Value = "value", Layers = "layers", LayerName = "layer_name", LayerIndex = "layer_index",
                Weight = "weight", State = "state", Transition = "transition", HasState = "has_state", Kept = "kept";
        }

        // What the match shows, which the runner reads for GDScript's PurrAnimator and this one: null with no runner, or
        // outside the tree
        GodotObject Shown() => IsInsideTree() ? GetNodeOrNull(Names.Runner)?.Get(Names.Animators).AsGodotObject() : null;

        // Whether the match has this animator, so that a change by plain C# is left undone, and said
        bool Kept(string change, string instead = "Change it in a [Simulate] method, and use a [Command] to ask for it from here.") =>
            Shown()?.Call(Names.Kept, this, change, instead).AsBool() ?? false;

        const string OwnIK = "Set it every tick in a [Simulate] method. For IK that only this machine shows, add a skeleton modifier, " +
            "like LookAtModifier3D, under the Skeleton3D.";

        public static int StringToHash(string name)
        {
            uint crc = 0xFFFFFFFFu;
            foreach (var b in Encoding.UTF8.GetBytes(name ?? ""))
            {
                crc ^= b;
                for (int k = 0; k < 8; k++)
                    crc = (crc & 1) != 0 ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
            }
            return unchecked((int)~crc);
        }

        public float GetFloat(string name) => GetFloat(StringToHash(name));
        public float GetFloat(int id) => Shown()?.Call(Names.Value, this, id).AsSingle() ?? 0f;
        public bool GetBool(string name) => GetFloat(name) != 0f;
        public bool GetBool(int id) => GetFloat(id) != 0f;
        public int GetInteger(string name) => (int)GetFloat(name);
        public int GetInteger(int id) => (int)GetFloat(id);

        public void SetFloat(string name, float value) => Kept("call SetFloat");
        public void SetFloat(int id, float value) => Kept("call SetFloat");
        public void SetFloat(string name, float value, float dampTime, float deltaTime) => Kept("call SetFloat");
        public void SetFloat(int id, float value, float dampTime, float deltaTime) => Kept("call SetFloat");
        public void SetBool(string name, bool value) => Kept("call SetBool");
        public void SetBool(int id, bool value) => Kept("call SetBool");
        public void SetInteger(string name, int value) => Kept("call SetInteger");
        public void SetInteger(int id, int value) => Kept("call SetInteger");
        public void SetTrigger(string name) => Kept("call SetTrigger");
        public void SetTrigger(int id) => Kept("call SetTrigger");
        public void ResetTrigger(string name) => Kept("call ResetTrigger");
        public void ResetTrigger(int id) => Kept("call ResetTrigger");

        public string GetLayerName(int layerIndex) => Shown()?.Call(Names.LayerName, this, layerIndex).AsString() ?? "";
        public int GetLayerIndex(string layerName) => Shown()?.Call(Names.LayerIndex, this, layerName).AsInt32() ?? -1;
        public float GetLayerWeight(int layerIndex) => Shown()?.Call(Names.Weight, this, layerIndex).AsSingle() ?? 0f;
        public void SetLayerWeight(int layerIndex, float weight) => Kept("call SetLayerWeight");

        public AnimatorStateInfo GetCurrentAnimatorStateInfo(int layerIndex = 0) => StateOf(layerIndex, false);
        public AnimatorStateInfo GetNextAnimatorStateInfo(int layerIndex = 0) => StateOf(layerIndex, true);
        AnimatorStateInfo StateOf(int layer, bool next) => Shown() is { } shown ? new AnimatorStateInfo(shown.Call(Names.State, this, layer, next).AsGodotDictionary()) : default;
        public AnimatorTransitionInfo GetAnimatorTransitionInfo(int layerIndex = 0) => Shown() is { } shown ? new AnimatorTransitionInfo(shown.Call(Names.Transition, this, layerIndex).AsGodotDictionary()) : default;
        public bool IsInTransition(int layerIndex = 0) => Shown() is { } shown && shown.Call(Names.State, this, layerIndex, true).AsGodotDictionary().Count > 0;
        public bool HasState(int layerIndex, int stateID) => Shown()?.Call(Names.HasState, this, layerIndex, stateID).AsBool() ?? false;

        public void Play(string stateName, int layer = -1, float normalizedTime = float.NegativeInfinity) => Kept("call Play");
        public void Play(int stateNameHash, int layer = -1, float normalizedTime = float.NegativeInfinity) => Kept("call Play");
        public void PlayInFixedTime(string stateName, int layer = -1, float fixedTime = float.NegativeInfinity) => Kept("call PlayInFixedTime");
        public void PlayInFixedTime(int stateNameHash, int layer = -1, float fixedTime = float.NegativeInfinity) => Kept("call PlayInFixedTime");
        public void CrossFade(string stateName, float normalizedTransitionDuration, int layer = -1, float normalizedTimeOffset = float.NegativeInfinity, float normalizedTransitionTime = 0f) => Kept("call CrossFade");
        public void CrossFade(int stateHashName, float normalizedTransitionDuration, int layer = -1, float normalizedTimeOffset = float.NegativeInfinity, float normalizedTransitionTime = 0f) => Kept("call CrossFade");
        public void CrossFadeInFixedTime(string stateName, float fixedTransitionDuration, int layer = -1, float fixedTimeOffset = 0f, float normalizedTransitionTime = 0f) => Kept("call CrossFadeInFixedTime");
        public void CrossFadeInFixedTime(int stateHashName, float fixedTransitionDuration, int layer = -1, float fixedTimeOffset = 0f, float normalizedTransitionTime = 0f) => Kept("call CrossFadeInFixedTime");
        public void Rebind() => Kept("call Rebind");

        // The match's IK, for this tick: set it every tick it should hold. A skeleton modifier under the Skeleton3D is the
        // way for IK that only this machine shows

        /// <summary>Has the match put a bone at a place in the world, by turning it and the two bones above it: a hand or a foot, by its name in the <see cref="Skeleton3D"/>. Give it a weight too, with <see cref="SetIKPositionWeight"/>.</summary>
        public void SetIKPosition(string bone, Vector3 position) => Kept("call SetIKPosition", OwnIK);
        /// <summary>How far the bone goes to its place, from 0 (where the animation has it) to 1.</summary>
        public void SetIKPositionWeight(string bone, float weight) => Kept("call SetIKPositionWeight", OwnIK);
        /// <summary>Turns the bone to a rotation in the world. Give it a weight too, with <see cref="SetIKRotationWeight"/>.</summary>
        public void SetIKRotation(string bone, Quaternion rotation) => Kept("call SetIKRotation", OwnIK);
        /// <summary>How far the bone turns to its rotation, from 0 (as the animation has it) to 1.</summary>
        public void SetIKRotationWeight(string bone, float weight) => Kept("call SetIKRotationWeight", OwnIK);
        /// <summary>Where in the world the limb's elbow or knee points. <paramref name="bone"/> is the limb's end, as in <see cref="SetIKPosition"/>.</summary>
        public void SetIKHintPosition(string bone, Vector3 position) => Kept("call SetIKHintPosition", OwnIK);
        /// <summary>How far the elbow or knee turns to its hint, from 0 to 1.</summary>
        public void SetIKHintPositionWeight(string bone, float weight) => Kept("call SetIKHintPositionWeight", OwnIK);
        /// <summary>Has the head look at a place in the world. Give it a weight too, with <see cref="SetLookAtWeight"/>.</summary>
        public void SetLookAtPosition(Vector3 position) => Kept("call SetLookAtPosition", OwnIK);
        /// <summary>How far the head turns to look, and how much of it the body, the head and the eyes take, each from 0 to 1. <paramref name="clampWeight"/> is how much of a half turn it never makes.</summary>
        public void SetLookAtWeight(float weight, float bodyWeight, float headWeight, float eyesWeight, float clampWeight) => Kept("call SetLookAtWeight", OwnIK);
        /// <summary>How far the head turns to look, from 0 to 1.</summary>
        public void SetLookAtWeight(float weight) => Kept("call SetLookAtWeight", OwnIK);
        public void SetLookAtWeight(float weight, float bodyWeight) => Kept("call SetLookAtWeight", OwnIK);
        public void SetLookAtWeight(float weight, float bodyWeight, float headWeight) => Kept("call SetLookAtWeight", OwnIK);
        public void SetLookAtWeight(float weight, float bodyWeight, float headWeight, float eyesWeight) => Kept("call SetLookAtWeight", OwnIK);
        /// <summary>The bone that looks, on a skeleton whose head isn't named <c>Head</c>. It looks along its skeleton's +Z.</summary>
        public void SetLookAtHead(string bone) => Kept("call SetLookAtHead", OwnIK);
    }
}
