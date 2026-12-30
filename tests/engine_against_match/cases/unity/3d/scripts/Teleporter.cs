using PurrNet.Cheetah;
using UnityEngine;

// Puts its body elsewhere at `when`: 0 by transform.position, 1 by the body's position, 2 by MovePosition, 3 by both of transform's
public class Teleporter : SimulatedIdentity
{
    public Vector3 to, turned;
    public int when = 25, how, ticks;
    public Vector3 told, bodyAt;
    PurrRigidbody body;

    void Awake() { body = GetComponent<PurrRigidbody>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == when)
        {
            if (how == 0) transform.position = to;
            else if (how == 1) body.position = to;
            else if (how == 2) body.MovePosition(to);
            else transform.SetPositionAndRotation(to, Quaternion.Euler(turned));
        }
        told = transform.position;
        bodyAt = body.position;
    }
}
