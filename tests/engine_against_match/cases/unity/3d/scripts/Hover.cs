using PurrNet.Cheetah;
using UnityEngine;

// Holds its body up by four rays and AddForceAtPosition
public class Hover : SimulatedIdentity
{
    public float rest = 1, spring = 120, damper = 12;
    PurrRigidbody body;

    void Awake() { body = GetComponent<PurrRigidbody>(); }

    [Simulate]
    void FixedUpdate()
    {
        for (int i = 0; i < 4; i++)
        {
            Vector3 corner = transform.TransformPoint(new Vector3(i % 2 == 0 ? -1 : 1, -0.2f, i < 2 ? -2 : 2));
            if (!Physics.Raycast(corner, -transform.up, out RaycastHit hit, rest)) continue;
            float up = Vector3.Dot(body.GetPointVelocity(corner), transform.up);
            body.AddForceAtPosition(transform.up * ((rest - hit.distance) * spring - up * damper), corner);
        }
    }
}
