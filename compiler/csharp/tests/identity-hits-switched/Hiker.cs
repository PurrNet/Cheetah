// The body a Boot is under: it hears the Zone's trigger as each of its colliders comes in, and the floor in its Boot.

using PurrNet.Cheetah;
using UnityEngine;

public class Hiker : SimulatedIdentity
{
    public int triggers, exits;

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other) => triggers += 1;

    [On<Events.Parted>]
    void OnTriggerExit(Collider other) => exits += 1;
}
