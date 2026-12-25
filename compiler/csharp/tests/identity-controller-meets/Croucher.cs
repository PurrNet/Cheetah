// A character on an object twice its size, whose code reads and sets its CharacterController's size: the object's, as
// Unity's are, whatever the size of the object is in the world. It crouches to half its height at its 10th tick.

using PurrNet.Cheetah;
using UnityEngine;

public class Croucher : SimulatedIdentity
{
    public float stood, across, crouched;
    public Vector3 middle;
    public int ticks;

    [Simulate] public void OnTick()
    {
        var controller = GetComponent<CharacterController>();
        ticks += 1;
        if (ticks == 1)
        {
            stood = controller.height;
            across = controller.radius;
            controller.radius *= 0.5f;
        }
        if (ticks == 10)
        {
            controller.height = 1;
            controller.center += Vector3.down * 0.5f;
        }
        crouched = controller.height;
        middle = controller.center;
        controller.SimpleMove(Vector3.zero);
    }
}
