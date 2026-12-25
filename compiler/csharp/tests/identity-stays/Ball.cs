// A ball resting on the floor inside the zone: OnTriggerStay of the zone every tick, OnCollisionStay of the floor
// while it is awake.

using PurrNet.Cheetah;
using UnityEngine;

public class Ball : SimulatedIdentity
{
    public int triggers, floors;

    [On<Events.Touched>]
    void OnTriggerStay(Collider other) => triggers += 1;

    [On<Events.Touched>]
    void OnCollisionStay(Collision collision) => floors += 1;
}
