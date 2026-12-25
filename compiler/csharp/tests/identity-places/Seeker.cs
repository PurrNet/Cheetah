using PurrNet.Cheetah;
using UnityEngine;

// Reads: nothing here changes a Transform, so every method runs its entities on threads
public class Seeker : SimulatedIdentity
{
    public Mark target;
    public Vector3 at;
    public Vector3 aim;
    public Quaternion facing;
    public Matrix4x4 matrix;
    public float reach = 4;

    // ---- The entity's own, in the world ----

    // Its place is Purr's `position`; its rotation is its own after each parent's (UnityWorldRotation), and the
    // directions are that rotation's
    [Simulate]
    void Own()
    {
        at = transform.position;
        facing = transform.rotation;
        aim = transform.forward + transform.up + transform.right;
        at += transform.lossyScale;
    }

    // Its matrix is its own after its parents' (UnityLocalToWorld): points and vectors go through it, directions
    // through the rotation
    [Simulate]
    void OwnSpaces()
    {
        matrix = transform.localToWorldMatrix;
        matrix = transform.worldToLocalMatrix;
        at = transform.TransformPoint(aim);
        at = transform.InverseTransformPoint(at);
        aim = transform.TransformVector(1, 2, 3);
        aim = transform.InverseTransformVector(aim);
        aim = transform.TransformDirection(Vector3.forward);
        aim = transform.InverseTransformDirection(aim.x, aim.y, aim.z);
    }

    [Simulate]
    void OwnBoth()
    {
        transform.GetPositionAndRotation(out var place, out var way);
        at = place;
        facing = way;
    }

    // A name for the Transform reads the same
    [Simulate]
    void OwnNamed()
    {
        var t = transform;
        aim = t.forward * reach;
    }

    // A function is handed the World and the entity with the Transform
    [Simulate]
    void OwnThrough() => at = Ahead(reach);

    Vector3 Ahead(float far) => transform.position + transform.forward * far;

    // ---- Another entity's, through the reference ----

    // Its place is its matrix's (world.LocalToWorld), one lookup; its rotation goes up from it (UnityRotationOf)
    [Simulate]
    void Other()
    {
        at = target.transform.position; // expect: PCS0938
        facing = target.transform.rotation;
        aim = target.transform.forward + target.transform.up + target.transform.right;
        at += target.transform.lossyScale;
        at += target.transform.localPosition + target.transform.localScale;
        facing = target.transform.localRotation;
    }

    [Simulate]
    void OtherSpaces()
    {
        matrix = target.transform.localToWorldMatrix; // expect: PCS0938
        matrix = target.transform.worldToLocalMatrix;
        at = target.transform.TransformPoint(aim);
        at = target.transform.InverseTransformPoint(at);
        aim = target.transform.TransformVector(aim);
        aim = target.transform.InverseTransformVector(aim);
        aim = target.transform.TransformDirection(aim);
        aim = target.transform.InverseTransformDirection(aim);
    }

    [Simulate]
    void OtherBoth()
    {
        target.transform.GetPositionAndRotation(out var place, out var way); // expect: PCS0938
        target.transform.GetLocalPositionAndRotation(out var own, out facing);
        at = place + own;
        aim = way * Vector3.forward;
    }

    // What names the entity can be reached through another reference, or be the entity's GameObject
    [Simulate]
    void OtherChain()
    {
        at = target.next.transform.position; // expect: PCS0938
        aim = target.gameObject.transform.forward;
    }

    // The distance to what it looks at, the everyday use
    [Simulate]
    void Near()
    {
        if (target == null) return;
        if (Vector3.Distance(transform.position, target.transform.position) < reach) aim = Vector3.zero;
    }

    // As the tick started, an entity's own values are kept: its place in the world then is not
    [Simulate]
    void Before() => at = target.Previous().transform.localPosition; // expect: PCS0938
}
