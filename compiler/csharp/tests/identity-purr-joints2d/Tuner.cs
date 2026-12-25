// The members the other rigs don't set, on one box held to the world by a weld, a rope, a spring and a slider (each
// its own static body, as the bake writes one to the world): set at its first tick and read back each tick. Its rope is
// connected to another body at its third tick and to the world again at its sixth, and meets what it holds from its
// second
using PurrNet.Cheetah;
using UnityEngine;

public class Tuner : SimulatedIdentity
{
    public PurrRigidbody2D other;
    public int ticks;
    public float frequency, damping, low, high, ropeLength, springLength, slid, reference;
    public bool limited, rope, collides, connected, toOther;

    [Simulate]
    void FixedUpdate()
    {
        var weld = GetComponent<PurrFixedJoint2D>();
        var distance = GetComponent<PurrDistanceJoint2D>();
        var spring = GetComponent<PurrSpringJoint2D>();
        var slider = GetComponent<PurrSliderJoint2D>();
        ticks += 1;
        if (ticks == 1)
        {
            weld.frequency = 3;
            weld.dampingRatio = 0.5f;
            slider.limits = new JointTranslationLimits2D { min = 0.5f, max = -0.25f };
            slider.useLimits = true;
            distance.maxDistanceOnly = true;
            distance.distance = 1.5f;
            spring.distance = 2;
        }
        else if (ticks == 2)
            distance.enableCollision = true;
        else if (ticks == 3)
            distance.connectedBody = other;
        else if (ticks == 6)
            distance.connectedBody = null;
        frequency = weld.frequency;
        damping = weld.dampingRatio;
        low = slider.limits.min;
        high = slider.limits.max;
        limited = slider.useLimits;
        slid = slider.jointTranslation;
        reference = slider.referenceAngle;
        rope = distance.maxDistanceOnly;
        ropeLength = distance.distance;
        springLength = spring.distance;
        collides = distance.enableCollision;
        connected = distance.connectedBody != null;
        toOther = distance.connectedBody == other;
    }
}
