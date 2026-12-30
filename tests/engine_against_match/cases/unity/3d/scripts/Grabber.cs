using PurrNet.Cheetah;
using UnityEngine;

// Holds a body by a joint of its own from tick 20 to 100, and lifts it
public class Grabber : SimulatedIdentity
{
    public GameObject box;
    public int ticks;
    PurrRigidbody body;
    PurrFixedJoint grip;

    void Awake() { body = GetComponent<PurrRigidbody>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == 20)
        {
            grip = gameObject.AddComponent<PurrFixedJoint>();
            grip.connectedBody = box.GetComponent<PurrRigidbody>();
        }
        if (ticks > 30 && ticks <= 80) body.MovePosition(body.position + new Vector3(1, 2, 0) * Match.deltaTime);
        if (ticks == 100) Destroy(grip);
    }
}
