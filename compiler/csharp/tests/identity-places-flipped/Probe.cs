using PurrNet.Cheetah;
using UnityEngine;

// What an entity reads of its own place in the world
public class Probe : SimulatedIdentity
{
    public Vector3 place, forward, right, up, scale, point, unpoint, direction, undirection, vector, unvector;
    public Quaternion facing;

    [Simulate]
    void Look()
    {
        var v = new Vector3(1, 2, 3);
        place = transform.position;
        facing = transform.rotation;
        forward = transform.forward;
        right = transform.right;
        up = transform.up;
        scale = transform.lossyScale;
        point = transform.TransformPoint(v);
        unpoint = transform.InverseTransformPoint(v);
        direction = transform.TransformDirection(v);
        undirection = transform.InverseTransformDirection(v);
        vector = transform.TransformVector(v);
        unvector = transform.InverseTransformVector(v);
    }
}
