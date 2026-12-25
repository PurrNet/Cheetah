// A kinematic body that goes through a trigger: OnTriggerEnter once, OnTriggerStay each tick it is in, from that
// tick, and none on the tick of its OnTriggerExit or after.

using PurrNet.Cheetah;
using UnityEngine;

public class Passer : SimulatedIdentity
{
    public int enters, stays, exits;

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other) => enters += 1;

    [On<Events.Touched>]
    void OnTriggerStay(Collider other) => stays += 1;

    [On<Events.Parted>]
    void OnTriggerExit(Collider other) => exits += 1;
}
