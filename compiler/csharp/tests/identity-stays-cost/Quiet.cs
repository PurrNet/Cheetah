// A trigger that hears only its Enter

using PurrNet.Cheetah;
using UnityEngine;

public class Quiet : SimulatedIdentity
{
    public int enters;

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other) => enters += 1;
}
