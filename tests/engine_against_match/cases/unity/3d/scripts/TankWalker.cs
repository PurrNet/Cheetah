using PurrNet.Cheetah;
using UnityEngine;

// Turns and walks forward, its way worked out from its transform
public class TankWalker : SimulatedIdentity
{
    public float turning = 60, walking = 2;
    public Vector3 speed;
    CharacterController controller;

    void Awake() { controller = GetComponent<CharacterController>(); }

    [Simulate]
    void FixedUpdate()
    {
        transform.Rotate(0, turning * Match.deltaTime, 0);
        Vector3 forward = transform.TransformDirection(Vector3.forward);
        controller.Move((forward * walking + Vector3.down) * Match.deltaTime);
        speed = controller.velocity;
    }
}
