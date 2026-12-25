// At rest on the floor at x -12 until its fifth tick, when Jump asks the physics (Physics2D.OverlapPoint) whether the
// floor is under it and throws itself up at 2 m/s. Jump is ordered after Look alone, and is still before the physics
// step, as a FixedUpdate is before Unity's 2D physics: the throw is in that tick's step. The glue's system that tells
// Box2D the ignored pairs (UnityEngine.IgnoredPairs2D, inside the stage) is written above the game's systems, so source order never
// puts a method of the game's that asks the physics between Box2D's Enter and the step.

using PurrNet.Cheetah;
using UnityEngine;

public class Vaulter2D : SimulatedIdentity
{
    public int ticks;
    public bool grounded;

    [Simulate]
    void Look() => ticks += 1;

    [Simulate, After(nameof(Look))]
    void Jump()
    {
        grounded = Physics2D.OverlapPoint(new Vector2(-12, -0.5f)) != null;
        if (ticks == 5 && grounded)
            GetComponent<PurrRigidbody2D>().linearVelocity = new Vector2(0, 2);
    }
}
