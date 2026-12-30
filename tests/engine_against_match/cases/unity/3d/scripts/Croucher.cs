using PurrNet.Cheetah;
using UnityEngine;

// Walks, crouched from tick 20 to 110
public class Croucher : SimulatedIdentity
{
    public int ticks;
    public float height;
    CharacterController controller;

    void Awake() { controller = GetComponent<CharacterController>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == 20) { controller.height = 1; controller.center = new Vector3(0, -0.5f, 0); }
        if (ticks == 110) { controller.height = 2; controller.center = Vector3.zero; }
        controller.Move(new Vector3(2.5f, -3, 0) * Match.deltaTime);
        height = controller.height;
    }
}
