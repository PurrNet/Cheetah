using PurrNet.Cheetah;
using UnityEngine;

// What a controller has
public class ControllerReader : SimulatedIdentity
{
    public float height, radius, slope, step, skin;
    public Vector3 center, speed;
    CharacterController controller;

    void Awake() { controller = GetComponent<CharacterController>(); }

    [Simulate]
    void FixedUpdate()
    {
        controller.Move(new Vector3(1, -1, 0) * Match.deltaTime);
        height = controller.height;
        radius = controller.radius;
        slope = controller.slopeLimit;
        step = controller.stepOffset;
        skin = controller.skinWidth;
        center = controller.center;
        speed = controller.velocity;
    }
}
