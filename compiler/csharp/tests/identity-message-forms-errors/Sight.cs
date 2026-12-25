using PurrNet.Cheetah;
using UnityEngine;

// A tick that takes a parameter: `[Simulate, With<Owner>] void OnTick(in Aim aim)` takes it directly
public class Sight : SimulatedIdentity
{
    public Vector3 target;

    [Simulate, With<Owner>]
    void Update(in Aim aim) // expect: PCS0584
    {
        target = aim.at;
    }
}

public struct Aim : ISingleton
{
    public Vector3 at;
}
