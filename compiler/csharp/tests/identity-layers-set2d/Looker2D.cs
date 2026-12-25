// Looks down through the Shifter2D each tick, once on Default's layer and once on Ghost's: on Default the ray meets the
// Shifter2D's top (4.5 meters down) while it's there, and the floor (6 down) once it's gone to Ghost, where the other
// ray meets it. -1 where a ray meets nothing.

using PurrNet.Cheetah;
using UnityEngine;

public class Looker2D : SimulatedIdentity
{
    public float onDefault = -1, onGhost = -1;

    [Simulate]
    void Look()
    {
        var seen = Physics2D.Raycast(transform.position, Vector2.down, 10f, LayerMask.GetMask("Default"));
        onDefault = seen ? seen.distance : -1;
        var ghost = Physics2D.Raycast(transform.position, Vector2.down, 10f, LayerMask.GetMask("Ghost"));
        onGhost = ghost ? ghost.distance : -1;
    }
}
