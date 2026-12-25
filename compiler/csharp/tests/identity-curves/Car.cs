// A car whose curves are made in its code as Unity makes them: Linear's, EaseInOut's and Constant's of numbers as
// written are constants (a field's default), and of values worked out as the game runs, made then. A curve of keys
// handed in is sorted by their times, as Unity's is.

using PurrNet.Cheetah;
using UnityEngine;

public class Car : SimulatedIdentity
{
    public AnimationCurve steerBySpeed = AnimationCurve.Linear(0f, 1f, 1f, 0.4f);
    public AnimationCurve ease = AnimationCurve.EaseInOut(0, 0, 2, 1);
    public AnimationCurve flat = AnimationCurve.Constant(0, 1, 5);
    public AnimationCurve made = new AnimationCurve(new Keyframe(1, 2), new Keyframe(0, 0, 0, 4));
    public AnimationCurve none = new AnimationCurve();
    public Gradient white = new Gradient();
    public float speed, steer, eased, held, first, slope, sorted, nothing;
    public int keys;
    public Color shade;

    [Simulate]
    void Drive()
    {
        speed += 0.25f;
        steer = steerBySpeed.Evaluate(speed);
        eased = ease.Evaluate(speed);
        keys = made.length + made.keys.Length;
        first = made[0].time + made.keys[1].value;
        slope = made[0].outTangent + made.keys[1].inTangent;
        var line = AnimationCurve.Linear(0, speed, 1, 2 * speed);
        held = line.Evaluate(0.5f) + flat.Evaluate(speed);
        var keyed = new AnimationCurve(new Keyframe(speed, 1), new Keyframe(0, 0));
        Keyframe[] given = { new Keyframe(2, 4), new Keyframe { time = 1, value = speed, outTangent = 0 } };
        sorted = keyed.Evaluate(speed / 2) + new AnimationCurve(given).Evaluate(1);
        nothing = none.Evaluate(speed) + none.length;
        shade = white.Evaluate(speed);
    }
}
