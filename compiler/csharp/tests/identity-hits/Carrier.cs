// The Rigidbody's object a Hitbox is under: it hears its child trigger's OnTriggerEnter too, as Unity's does.

using PurrNet.Cheetah;
using UnityEngine;

public class Carrier : SimulatedIdentity
{
    public int sensed;

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other) => sensed += 1;
}
