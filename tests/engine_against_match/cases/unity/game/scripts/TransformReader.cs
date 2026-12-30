using PurrNet.Cheetah;
using UnityEngine;

// What a Transform says of itself, each tick
public class TransformReader : SimulatedIdentity
{
    public Transform of;
    public Vector3 at, localAt, euler, localEuler, scale, forward, right, up, point, unpoint, direction, undirection, vector, unvector;
    public int children;

    [Simulate]
    void FixedUpdate()
    {
        Vector3 some = new Vector3(1, 2, 3);
        at = of.position;
        localAt = of.localPosition;
        euler = of.eulerAngles;
        localEuler = of.localEulerAngles;
        scale = of.lossyScale;
        forward = of.forward;
        right = of.right;
        up = of.up;
        point = of.TransformPoint(some);
        unpoint = of.InverseTransformPoint(some);
        direction = of.TransformDirection(some);
        undirection = of.InverseTransformDirection(some);
        vector = of.TransformVector(some);
        unvector = of.InverseTransformVector(some);
        children = of.childCount;
    }
}
