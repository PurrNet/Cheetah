// Looks down through the Switcher each tick, once on Default's layer and once on Ghost's: on Default the ray meets the
// Switcher's top (4.5 meters down) while its collider is on and on Default, and the floor (6 down) once it's off or on
// Ghost, where the other ray meets it once it's on again. -1 where a ray meets nothing. A ray of every layer's asks
// whether the collider it met is on (`hit.collider.enabled`), which a query only finds where it is.

using PurrNet.Cheetah;
using UnityEngine;

public class Looker : SimulatedIdentity
{
    public float onDefault = -1, onGhost = -1;
    public bool metOn;

    [Simulate]
    void Look()
    {
        onDefault = Physics.Raycast(transform.position, Vector3.down, out RaycastHit seen, 10f, LayerMask.GetMask("Default")) ? seen.distance : -1;
        onGhost = Physics.Raycast(transform.position, Vector3.down, out RaycastHit ghost, 10f, LayerMask.GetMask("Ghost")) ? ghost.distance : -1;
        metOn = Physics.Raycast(transform.position, Vector3.down, out RaycastHit any, 10f) && any.collider.enabled;
    }
}
