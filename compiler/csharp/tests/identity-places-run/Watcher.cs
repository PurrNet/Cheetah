using PurrNet.Cheetah;
using UnityEngine;

// What an entity reads of another's place in the world: the same numbers the other reads of its own
public class Watcher : SimulatedIdentity
{
    public Probe target;
    public Vector3 place;
    public Quaternion facing;
    public Vector3 forward;
    public Vector3 right;
    public Vector3 scale;
    public Vector3 point;
    public Vector3 back;
    public Vector3 direction;
    public Matrix4x4 matrix;

    [Simulate]
    void Watch()
    {
        place = target.transform.position; // expect: PCS0938
        facing = target.transform.rotation;
        forward = target.transform.forward;
        right = target.transform.right;
        scale = target.transform.lossyScale;
        point = target.transform.TransformPoint(new Vector3(0, 0, 1));
        back = target.transform.InverseTransformPoint(point);
        direction = target.transform.TransformDirection(Vector3.forward);
        matrix = target.transform.localToWorldMatrix;
    }
}
