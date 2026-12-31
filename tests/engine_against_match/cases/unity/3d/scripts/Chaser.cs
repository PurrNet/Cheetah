using PurrNet.Cheetah;
using UnityEngine;

// Goes to its target as a homing missile does: turned by Slerp, its speed along its nose
public class Chaser : SimulatedIdentity
{
    public Transform target;
    public float speed = 6, turning = 3;
    PurrRigidbody body;

    void Awake() { body = GetComponent<PurrRigidbody>(); }

    [Simulate]
    void FixedUpdate()
    {
        Vector3 to = (target.position - transform.position).normalized;
        body.MoveRotation(Quaternion.Slerp(transform.rotation, Quaternion.LookRotation(to), turning * Match.deltaTime));
        body.linearVelocity = transform.forward * speed;
    }
}
