// A ground check: a ray down from 2 meters over the ledge, of its layer alone (a mask kept as an int), its hit taken as
// a bool as Unity's is, and what the hit names reached as Unity's are: `hit.transform` the ledge's place,
// `hit.collider.GetComponent<Target2D>()` its Target2D. Then a ray of the Default layer alone (a LayerMask, its bits),
// which passes the ledge by and meets the floor, a line that stops short, and Physics 2D's matrix read.

using PurrNet.Cheetah;
using UnityEngine;

public class Grounder2D : SimulatedIdentity
{
    public int ground = 1 << 8;
    public LayerMask floorMask = 1;
    public bool onLedge, onFloor, line, ignores;
    public float height, fraction, floorHeight;
    public Vector2 normal, point, centroid, ledge;

    [Simulate]
    void Look()
    {
        var hit = Physics2D.Raycast(transform.position, Vector2.down, 5f, ground);
        onLedge = hit;
        if (hit)
        {
            height = hit.distance; // 1.5: from 3 to the ledge's top
            fraction = hit.fraction; // 0.3: of the 5 meters asked
            normal = hit.normal; // up
            point = hit.point; // (5, 1.5)
            centroid = hit.centroid; // where the ray met, as it's a ray
            ledge = hit.transform.position; // (5, 1)
            var target = hit.collider.GetComponent<Target2D>();
            if (target != null)
                target.hits += 1;
        }
        RaycastHit2D floor = Physics2D.Raycast(transform.position, Vector2.down, 5f, floorMask);
        onFloor = floor.collider != null;
        floorHeight = floor.distance; // 2.5: through the ledge, which isn't on Default
        line = Physics2D.Linecast(transform.position, new Vector2(5, 1.6f), ground); // stops a tenth short of the ledge
        ignores = Physics2D.GetIgnoreLayerCollision(0, 8); // a folder's matrix is Unity's default: every layer meets
    }
}
