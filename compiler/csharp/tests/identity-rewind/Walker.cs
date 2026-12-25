using PurrNet.Cheetah;
using UnityEngine;

public class Walker : SimulatedIdentity
{
    public float speed = 4f;

    [Simulate]
    void Stride(PurrCharacterController controller)
    {
        if (!controller.rewind) controller.rewind = true;
        if (!controller.enabled) controller.enabled = true;
        controller.Move(Vector3.forward * speed * Match.deltaTime);
    }
}
