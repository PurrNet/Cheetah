using PurrNet.Cheetah;
using UnityEngine;

// Unity's page of OnControllerColliderHit
public class Shover : SimulatedIdentity
{
    public float pushPower = 2;
    public int hits;
    CharacterController controller;

    void Awake() { controller = GetComponent<CharacterController>(); }

    [Simulate]
    void FixedUpdate() { controller.Move(new Vector3(3, -2, 0) * Match.deltaTime); }

    void OnControllerColliderHit(ControllerColliderHit hit)
    {
        PurrRigidbody body = hit.gameObject.GetComponent<PurrRigidbody>();
        if (body == null || body.isKinematic) return;
        if (hit.moveDirection.y < -0.3f) return;
        hits++;
        body.linearVelocity = new Vector3(hit.moveDirection.x, 0, hit.moveDirection.z) * pushPower;
    }
}
