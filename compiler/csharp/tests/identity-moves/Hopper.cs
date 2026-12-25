// A dynamic Rigidbody sent somewhere with MovePosition, which Unity puts there as the step starts, as setting its
// position would: on its twentieth tick it's sent 4 m up at x -15, and falls from there in that tick's step.

using PurrNet.Cheetah;
using UnityEngine;

public class Hopper : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void Hop()
    {
        ticks += 1;
        if (ticks == 20)
            GetComponent<PurrRigidbody>().MovePosition(new Vector3(-15, 4, -3));
    }
}
