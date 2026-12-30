using PurrNet.Cheetah;
using UnityEngine;

// Walks, and is put back at tick 40
public class Respawner : SimulatedIdentity
{
    public bool off, grounded;
    public int ticks;
    CharacterController controller;

    void Awake() { controller = GetComponent<CharacterController>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == 40)
        {
            if (off) controller.enabled = false;
            transform.position = new Vector3(-5, 1.08f, 3);
            if (off) controller.enabled = true;
        }
        controller.Move(new Vector3(2, -2, 0) * Match.deltaTime);
        grounded = controller.isGrounded;
    }
}
