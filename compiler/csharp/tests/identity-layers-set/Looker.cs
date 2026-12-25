// Looks down through the Shifter each tick, once on Default's layer and once on Ghost's: on Default the ray meets the
// Shifter's top (4.5 meters down) while it's there, and the floor (6 down) once it's gone to Ghost, where the other ray
// meets it. -1 where a ray meets nothing.

using PurrNet.Cheetah;
using UnityEngine;

public class Looker : SimulatedIdentity
{
    public float onDefault = -1, onGhost = -1;

    [Simulate]
    void Look()
    {
        onDefault = Physics.Raycast(transform.position, Vector3.down, out RaycastHit seen, 10f, LayerMask.GetMask("Default")) ? seen.distance : -1;
        onGhost = Physics.Raycast(transform.position, Vector3.down, out RaycastHit ghost, 10f, LayerMask.GetMask("Ghost")) ? ghost.distance : -1;
    }
}
