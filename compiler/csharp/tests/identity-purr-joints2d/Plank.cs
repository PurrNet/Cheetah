// A plank welded to the world at its left end, on a prefab spawned turned a quarter (Level): its turn as the match
// has it, which the weld holds where it was spawned, as Unity's anchors turn with the object
using PurrNet.Cheetah;
using UnityEngine;

public class Plank : SimulatedIdentity
{
    public float angle;
    public Vector2 at;

    [Simulate]
    void FixedUpdate()
    {
        var body = GetComponent<PurrRigidbody2D>();
        angle = body.rotation;
        at = body.position;
    }
}
