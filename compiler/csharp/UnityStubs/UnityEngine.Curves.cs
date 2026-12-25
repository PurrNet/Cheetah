// More stand-ins for UnityEngine, beside UnityEngine.cs: a curve and a gradient, as the Inspector edits them, with
// the members Unity's own have. What the simulation does with them is Lowerer.Unity.Curves.cs.

namespace UnityEngine
{
    public enum WrapMode
    {
        Once = 1,
        Loop = 2,
        PingPong = 4,
        Default = 0,
        ClampForever = 8,
        Clamp = 1,
    }

    public enum WeightedMode
    {
        None = 0,
        In = 1,
        Out = 2,
        Both = 3,
    }

    public struct Keyframe
    {
        public Keyframe(float time, float value) { this.time = time; this.value = value; inTangent = outTangent = inWeight = outWeight = 0; weightedMode = WeightedMode.None; }
        public Keyframe(float time, float value, float inTangent, float outTangent) { this.time = time; this.value = value; this.inTangent = inTangent; this.outTangent = outTangent; inWeight = outWeight = 0; weightedMode = WeightedMode.None; }
        public Keyframe(float time, float value, float inTangent, float outTangent, float inWeight, float outWeight) { this.time = time; this.value = value; this.inTangent = inTangent; this.outTangent = outTangent; this.inWeight = inWeight; this.outWeight = outWeight; weightedMode = WeightedMode.Both; }
        public float time { get; set; }
        public float value { get; set; }
        public float inTangent { get; set; }
        public float outTangent { get; set; }
        public float inWeight { get; set; }
        public float outWeight { get; set; }
        public WeightedMode weightedMode { get; set; }
    }

    public class AnimationCurve
    {
        public AnimationCurve() { }
        public AnimationCurve(params Keyframe[] keys) { }
        public float Evaluate(float time) => 0;
        public Keyframe[] keys { get => null; set { } }
        public Keyframe this[int index] => default;
        public int length => 0;
        public WrapMode preWrapMode { get; set; }
        public WrapMode postWrapMode { get; set; }
        public int AddKey(float time, float value) => 0;
        public int AddKey(Keyframe key) => 0;
        public int MoveKey(int index, Keyframe key) => 0;
        public void RemoveKey(int index) { }
        public void ClearKeys() { }
        public void SmoothTangents(int index, float weight) { }
        public void CopyFrom(AnimationCurve other) { }
        public static AnimationCurve Linear(float timeStart, float valueStart, float timeEnd, float valueEnd) => null;
        public static AnimationCurve EaseInOut(float timeStart, float valueStart, float timeEnd, float valueEnd) => null;
        public static AnimationCurve Constant(float timeStart, float timeEnd, float value) => null;
    }

    public enum GradientMode
    {
        Blend = 0,
        Fixed = 1,
        PerceptualBlend = 2,
    }

    public struct GradientColorKey
    {
        public GradientColorKey(Color col, float time) { color = col; this.time = time; }
        public Color color;
        public float time;
    }

    public struct GradientAlphaKey
    {
        public GradientAlphaKey(float alpha, float time) { this.alpha = alpha; this.time = time; }
        public float alpha;
        public float time;
    }

    public class Gradient
    {
        public Gradient() { }
        public Color Evaluate(float time) => default;
        public GradientColorKey[] colorKeys { get => null; set { } }
        public GradientAlphaKey[] alphaKeys { get => null; set { } }
        public GradientMode mode { get; set; }
        public void SetKeys(GradientColorKey[] colorKeys, GradientAlphaKey[] alphaKeys) { }
    }
}
