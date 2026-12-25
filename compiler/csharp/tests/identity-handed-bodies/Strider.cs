// Unity's CharacterController the same way: the object's own, the Box3D package's.

using PurrNet.Cheetah;
using UnityEngine;

public class Strider : SimulatedIdentity
{
    public bool grounded;

    [Simulate]
    void Walk(CharacterController controller)
    {
        controller.Move(Vector3.forward * Match.deltaTime);
        grounded = controller.isGrounded;
    }
}
