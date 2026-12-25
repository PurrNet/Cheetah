using PurrNet.Cheetah;
using UnityEngine;

// The money, which grows each frame.
public class Bank : SimulatedIdentity
{
    public static int Money = 100;

    [Simulate]
    void OnTick()
    {
        Money += 1;
    }
}
