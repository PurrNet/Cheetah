// In a game whose simulated code turns nothing off, the match never turns an object back either: the warning says only
// what is so, that this machine alone has it off.

using PurrNet.Cheetah;
using UnityEngine;

public class Door : SimulatedIdentity
{
    public int opened;

    [Simulate]
    void OnTick() => opened += 1;

    void Start() => gameObject.SetActive(false); // expect: PCS0944
}
