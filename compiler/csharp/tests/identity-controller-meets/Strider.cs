// A character walked by SimpleMove along +x at its speed, which gravity takes where it has nothing under it. One lets
// bodies through, or takes steps no higher than its step offset, as its Inspector says; one turns its controller off
// at a tick. It counts the triggers it walks into, as Unity tells it of them.

using PurrNet.Cheetah;
using UnityEngine;

public class Strider : SimulatedIdentity
{
    public float speed = 3;
    public int offAt;       // The tick it turns its controller off at, none at 0
    public bool through;    // Lets bodies through
    public float step = -1; // Its step offset, where 0 or more
    public bool grounded, off, letsThrough;
    public float climbs;
    public int ticks, gates;
    CharacterController controller;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        controller = GetComponent<CharacterController>();
        if (through)
            controller.detectCollisions = false;
        if (step >= 0)
            controller.stepOffset = step;
    }

    [Simulate] public void OnTick()
    {
        ticks += 1;
        if (ticks == offAt)
            controller.enabled = false;
        off = !controller.enabled;
        letsThrough = !controller.detectCollisions;
        climbs = controller.stepOffset;
        grounded = controller.SimpleMove(Vector3.right * speed);
    }

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other)
    {
        if (other.GetComponent<Gate>() != null)
            gates += 1;
    }
}
