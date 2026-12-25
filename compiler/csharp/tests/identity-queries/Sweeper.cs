// The casts, from (0, 3, 0) toward the wall's face at z 9.5: a sphere, a box and a capsule, how far each goes before
// it meets the wall. Then a sphere that starts in the floor: a single cast passes what it starts in by, as Unity's
// does, and an All cast meets it at no distance, its normal against the way and its point zero, as Unity's. The methods
// it calls ask too, handed the package's world by it.

using PurrNet.Cheetah;
using UnityEngine;

public class Sweeper : SimulatedIdentity
{
    public float sphere, box, capsule;
    public Vector3 point, facing;
    public int walls;
    public bool passedStart;
    public int startAll;
    public Vector3 startNormal, startPoint;

    [Simulate]
    void Sweep()
    {
        if (Physics.SphereCast(transform.position, 0.5f, Vector3.forward, out RaycastHit ball, 20f))
        {
            sphere = ball.distance; // 9: its front, half a meter ahead, meets the face at 9.5
            point = ball.point; // (0, 3, 9.5)
            facing = ball.normal; // (0, 0, -1)
        }
        if (Physics.BoxCast(transform.position, Vector3.one * 0.5f, Vector3.forward, out RaycastHit block, Quaternion.identity, 20f))
            box = block.distance; // 9
        Pill();
        FromInside();
    }

    void Pill()
    {
        var top = transform.position + Vector3.up * 0.5f;
        if (Physics.CapsuleCast(transform.position - Vector3.up * 0.5f, top, 0.25f, Vector3.forward, out RaycastHit pill, 20f))
            capsule = pill.distance; // 9.25: a quarter of a meter ahead
        walls = Physics.BoxCastAll(transform.position, Vector3.one * 0.5f, Vector3.forward, Quaternion.identity, 20f).Length
                + Physics.CapsuleCastAll(transform.position - Vector3.up * 0.5f, top, 0.25f, Vector3.forward, 20f).Length; // 2
    }

    void FromInside()
    {
        var low = new Vector3(0, 0.75f, 0); // the sphere's bottom a quarter of a meter into the floor
        passedStart = !Physics.SphereCast(new Ray(low, Vector3.right), 0.5f, 3f); // nothing else 3 meters along x
        var met = Physics.SphereCastAll(low, 0.5f, Vector3.right, 3f);
        startAll = met.Length; // 1: the floor
        if (met.Length > 0)
        {
            startNormal = met[0].normal; // (-1, 0, 0)
            startPoint = met[0].point; // zero
        }
    }
}
