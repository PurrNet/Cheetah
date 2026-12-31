using PurrNet.Cheetah;
using UnityEngine;

// What the Transform of what a ray straight down meets says of itself, each tick
public class HitReader : SimulatedIdentity
{
    public Vector3 at, localAt, localEuler, scale;

    [Simulate]
    void FixedUpdate()
    {
        RaycastHit it;
        if (!Physics.Raycast(transform.position, Vector3.down, out it, 100)) return;
        at = it.transform.position;
        localAt = it.transform.localPosition;
        localEuler = it.transform.localEulerAngles;
        scale = it.transform.lossyScale;
    }
}
