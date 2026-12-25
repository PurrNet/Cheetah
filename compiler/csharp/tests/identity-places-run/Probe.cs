using PurrNet.Cheetah;
using UnityEngine;

// What an entity reads of its own place in the world
public class Probe : SimulatedIdentity
{
    public Vector3 place;
    public Quaternion facing;
    public Vector3 forward;
    public Vector3 right;
    public Vector3 up;
    public Vector3 scale;
    public Vector3 point;
    public Vector3 back;
    public Vector3 direction;
    public Vector3 vector;
    public Matrix4x4 matrix;

    [Simulate]
    void Look()
    {
        place = transform.position;
        facing = transform.rotation;
        forward = transform.forward;
        right = transform.right;
        up = transform.up;
        scale = transform.lossyScale;
        point = transform.TransformPoint(new Vector3(0, 0, 1));
        back = transform.InverseTransformPoint(point);
        direction = transform.TransformDirection(Vector3.forward);
        vector = transform.TransformVector(Vector3.forward);
        matrix = transform.localToWorldMatrix;
    }
}
