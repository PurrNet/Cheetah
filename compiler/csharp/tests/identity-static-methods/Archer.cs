using PurrNet.Cheetah;
using UnityEngine;

// Two simulated classes with static methods of one name and the same parameters, as C# allows: each is
// `Class_Name` in Purr, as an identity's method and constant are, and a call of one names its class's. A static
// class's methods keep their names (its members share the namespace).
public sealed class Archer : SimulatedIdentity
{
    public float aim, drawn;

    static float Step(float x) => x * 2f;

    [Simulate]
    void Aim()
    {
        aim = Step(aim) + Bowman.Step(1f);
        drawn = Rules.Step(aim, 1f);
    }
}
