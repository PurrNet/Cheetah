using PurrNet.Cheetah;
using UnityEngine;

// Goes after a target in one of the usual ways
public class Follow : SimulatedIdentity
{
    public Transform target;
    public int how;
    Vector3 velocity;
    float turning;

    [Simulate]
    void FixedUpdate()
    {
        Vector3 way = target.position - transform.position;
        if (how == 0) transform.position = Vector3.MoveTowards(transform.position, target.position, 3 * Match.deltaTime);
        if (how == 1) transform.position = Vector3.Lerp(transform.position, target.position, 0.1f);
        if (how == 2) transform.position = Vector3.SmoothDamp(transform.position, target.position, ref velocity, 0.3f);
        if (how == 3) transform.rotation = Quaternion.Slerp(transform.rotation, Quaternion.LookRotation(way), 0.1f);
        if (how == 4) transform.rotation = Quaternion.RotateTowards(transform.rotation, Quaternion.LookRotation(way), 90 * Match.deltaTime);
        if (how == 5) transform.eulerAngles = new Vector3(0, Mathf.SmoothDampAngle(transform.eulerAngles.y, Mathf.Atan2(way.x, way.z) * Mathf.Rad2Deg, ref turning, 0.3f), 0);
        if (how == 6) transform.forward = Vector3.RotateTowards(transform.forward, way.normalized, 2 * Match.deltaTime, 0);
        if (how == 7) transform.rotation = Quaternion.Lerp(transform.rotation, target.rotation, 0.1f);
        if (how == 8) transform.position = target.position + target.rotation * new Vector3(0, 2, -5);
        if (how == 9) transform.position = target.TransformPoint(0, 2, -5);
    }
}
