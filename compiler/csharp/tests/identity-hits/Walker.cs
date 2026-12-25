// A walker's body: it hears its own box's landings, and its GroundSensor's OnTriggerEnter, as Unity's Rigidbody's object
// hears a child trigger's; on its 80th tick it is thrown up.

using PurrNet.Cheetah;
using UnityEngine;

public class Walker : SimulatedIdentity
{
    public int ticks, landings, sensed;

    [Simulate]
    void Jump()
    {
        ticks += 1;
        if (ticks == 80)
            GetComponent<PurrRigidbody>().linearVelocity = new Vector3(0, 6, 0);
    }

    [On<Events.Touched>]
    void OnCollisionEnter(Collision collision) => landings += 1;

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other) => sensed += 1;
}
