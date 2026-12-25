using PurrNet.Cheetah;
using UnityEngine;

// What the crate rests on: it hears no exit as the crate goes off, and the enter again as it is back
public class Floor : SimulatedIdentity
{
    public int enters, exits;

    [On<Events.Touched>]
    void OnCollisionEnter(Collision collision) => enters += 1;

    [On<Events.Parted>]
    void OnCollisionExit(Collision collision) => exits += 1;
}
