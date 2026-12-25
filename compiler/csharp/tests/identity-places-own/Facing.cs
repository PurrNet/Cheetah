using PurrNet.Cheetah;
using UnityEngine;

// Reads of its own place in the world, in the method that runs each tick
public class Facing : SimulatedIdentity
{
    public Vector3 ahead, point, size;
    public Quaternion facing;

    [Simulate]
    void Look()
    {
        ahead = transform.position + transform.forward;
        facing = transform.rotation;
        point = transform.TransformPoint(Vector3.up);
        size = transform.lossyScale;
    }
}
