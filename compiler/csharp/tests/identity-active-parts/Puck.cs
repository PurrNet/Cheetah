using PurrNet.Cheetah;
using UnityEngine;

// What lies on a blade
public class Puck : SimulatedIdentity
{
    public int enters, exits;

    [On<Events.Touched>]
    void OnCollisionEnter(Collision collision) => enters += 1;

    [On<Events.Parted>]
    void OnCollisionExit(Collision collision) => exits += 1;
}
