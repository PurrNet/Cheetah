// A solid box under a falling body: it passes through a Zone's trigger and lands on the floor, and hears neither, as
// Unity's PhysX sends a solid collider's touches, a collision and its touch of another object's trigger, to the
// Rigidbody's object alone (the bake says so of a class like this one, and does not mark its part).

using PurrNet.Cheetah;
using UnityEngine;

public class Feet : SimulatedIdentity
{
    public int triggers, exits, collisions;

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other) => triggers += 1;

    [On<Events.Parted>]
    void OnTriggerExit(Collider other) => exits += 1;

    [On<Events.Touched>]
    void OnCollisionEnter(Collision collision) => collisions += 1;
}
