// A walker's body: it hears its Feet's landings, as Unity's 2D physics sends a child collider's collision to the
// Rigidbody2D's object too; on its 80th tick it is thrown up.

using PurrNet.Cheetah;
using UnityEngine;

public class Walker : SimulatedIdentity
{
    public int ticks, landings;

    [Simulate]
    void Jump()
    {
        ticks += 1;
        if (ticks == 80)
            GetComponent<PurrRigidbody2D>().linearVelocity = new Vector2(0, 6);
    }

    [On<Events.Touched2D>]
    void OnCollisionEnter2D(Collision2D collision) => landings += 1;
}
