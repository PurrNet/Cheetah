using PurrNet.Cheetah;
using UnityEngine;

// Unity's page of SimpleMove
public class SimpleWalker : SimulatedIdentity
{
    public Vector3 run, speed;
    public bool grounded;
    CharacterController controller;

    void Awake() { controller = GetComponent<CharacterController>(); }

    [Simulate]
    void FixedUpdate()
    {
        grounded = controller.SimpleMove(run);
        speed = controller.velocity;
    }
}
