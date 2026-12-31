using PurrNet.Cheetah;
using UnityEngine;

// Moves its transform each tick, as a script that knows of no physics does
public class Mover : SimulatedIdentity
{
    public Vector3 move, turn;
    public int until = 100000, ticks;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks > until) return;
        transform.Translate(move * Match.deltaTime, Space.World);
        transform.Rotate(turn * Match.deltaTime);
    }
}
