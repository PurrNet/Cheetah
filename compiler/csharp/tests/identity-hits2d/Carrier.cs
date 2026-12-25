// The Rigidbody2D's object a Hitbox is under: it hears its child trigger's OnTriggerEnter2D too, as Unity's does.

using PurrNet.Cheetah;
using UnityEngine;

public class Carrier : SimulatedIdentity
{
    public int sensed;

    [On<Events.Touched2D>]
    void OnTriggerEnter2D(Collider2D other) => sensed += 1;
}
