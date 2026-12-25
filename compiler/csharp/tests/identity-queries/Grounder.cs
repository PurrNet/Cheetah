// A ground check: a ray down from 3 meters over the ledge, of its layer alone (a mask kept as an int), and what the
// hit names reached as Unity's are: `hit.transform` the ledge's place, `hit.collider.GetComponent<Target>()` its Target.
// Then a ray of the default layer alone, which passes the ledge by and meets the floor. The method is handed the
// package's world and runs before its step, as FixedUpdate runs before PhysX's.

using PurrNet.Cheetah;
using UnityEngine;

public class Grounder : SimulatedIdentity
{
    public int ground = 1 << 8;
    public bool onLedge, onFloor;
    public float height, floorHeight;
    public Vector3 normal, ledge;

    [Simulate]
    void Look()
    {
        onLedge = Physics.Raycast(transform.position, Vector3.down, out RaycastHit hit, 5f, ground);
        if (onLedge)
        {
            height = hit.distance; // 1.5: from 3 to the ledge's top
            normal = hit.normal; // up
            ledge = hit.transform.position; // (5, 1, 0)
            var target = hit.collider.GetComponent<Target>();
            if (target != null)
                target.hits += 1;
        }
        onFloor = Physics.Raycast(new Ray(transform.position, Vector3.down * 3), out RaycastHit floor, 5f, 1);
        floorHeight = floor.distance; // 2.5: from 3 to the floor's top, through the ledge
    }
}
