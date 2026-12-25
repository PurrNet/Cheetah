// A trigger that hears only its Enter

using PurrNet.Cheetah;
using UnityEngine;

public class Quiet : SimulatedIdentity
{
    public int enters;

    [On<Events.Touched2D>]
    void OnTriggerEnter2D(Collider2D other) => enters += 1;
}
