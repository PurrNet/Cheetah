// A dynamic Rigidbody2D sent somewhere with MovePosition, which Unity's 2D takes there over the step as it does a
// kinematic one, gravity pulling on it in that step too, and gives back the speed it had: on its twentieth tick,
// falling, it's sent a meter up, and is there less what gravity pulled it in the step, falling as fast as before.

using PurrNet.Cheetah;
using UnityEngine;

public class Hopper : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void Hop()
    {
        ticks += 1;
        var rb = GetComponent<PurrRigidbody2D>();
        if (ticks == 20)
            rb.MovePosition(rb.position + new Vector2(0, 1));
    }
}
