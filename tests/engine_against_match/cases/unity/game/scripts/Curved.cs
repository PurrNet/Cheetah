using PurrNet.Cheetah;
using UnityEngine;

// Reads curves of the Inspector's before, along and after their keys
public class Curved : SimulatedIdentity
{
    public AnimationCurve eased = AnimationCurve.EaseInOut(0, 0, 1, 1), looped, bounced, weighted;
    public int ticks;
    public float t, ease, loop, bounce, weigh;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        t = ticks * 0.1f - 1.5f;
        ease = eased.Evaluate(t);
        loop = looped.Evaluate(t);
        bounce = bounced.Evaluate(t);
        weigh = weighted.Evaluate(t);
    }
}
