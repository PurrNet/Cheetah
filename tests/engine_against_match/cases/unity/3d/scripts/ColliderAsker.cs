using PurrNet.Cheetah;
using UnityEngine;

// The collider its ray hit
public class ColliderAsker : SimulatedIdentity
{
    public int layer;
    public Vector3 at;

    [Simulate]
    void FixedUpdate()
    {
        if (!Physics.Raycast(transform.position, Vector3.right, out RaycastHit hit, 100f)) return;
        layer = hit.collider.gameObject.layer;
        at = hit.collider.transform.position;
    }
}
