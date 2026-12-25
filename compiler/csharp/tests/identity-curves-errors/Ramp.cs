// What the simulation's code can't do with a curve or a gradient, each said where it is written: change one, whose
// keys are the Inspector's, baked into the build (PCS0567), or read what it doesn't keep of one (PCS0568).

using PurrNet.Cheetah;
using UnityEngine;

public class Ramp : SimulatedIdentity
{
    public AnimationCurve curve;
    public Gradient gradient;
    public float value;
    public Color color;

    [Simulate]
    void Change()
    {
        curve.AddKey(1, 2); // expect: PCS0567
        curve.preWrapMode = WrapMode.Loop; // expect: PCS0567
        curve.keys[0].time = 3; // expect: PCS0567
        curve = AnimationCurve.Linear(0, 0, 1, 1); // expect: PCS0567
        gradient.SetKeys(null, null); // expect: PCS0567
        gradient.mode = GradientMode.Fixed; // expect: PCS0567
    }

    [Simulate]
    void Read()
    {
        value = (float)curve.postWrapMode; // expect: PCS0568
        value = (float)curve[0].weightedMode; // expect: PCS0568
        value = gradient.colorKeys.Length; // expect: PCS0568
        var weighted = new Keyframe(0, 1, 0, 0, 0.5f, 0.5f); // expect: PCS0568
        var key = new Keyframe { time = 1, weightedMode = WeightedMode.Both }; // expect: PCS0568
        var shaped = new AnimationCurve { preWrapMode = WrapMode.Loop }; // expect: PCS0568
        var colored = new GradientColorKey(Color.red, 0); // expect: PCS0568
        value = weighted.time + key.time + shaped.length;
    }
}
