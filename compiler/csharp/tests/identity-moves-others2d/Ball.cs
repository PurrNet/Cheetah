// Its own body, looked up in the middle of the method: sent a meter up on its fifth tick.

using PurrNet.Cheetah;
using UnityEngine;

public class Ball : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        if (ticks == 5 && TryGetComponent(out PurrRigidbody2D rb)) // expect: PCS0901
            rb.MovePosition(new Vector2(4, 1.25f));
    }
}
