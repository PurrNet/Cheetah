using PurrNet.Cheetah;
using UnityEngine;

public sealed class Bowman : SimulatedIdentity
{
    public float pull;

    public static float Step(float x) => x + 1f;

    [Simulate]
    void Pull() => pull = Step(pull);
}
