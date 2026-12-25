// A trigger under a walker, the usual ground check: it counts what it stands in and its landings, and how fast the
// walker came down on the ground as it landed (the touch's relativeVelocity, the walker's body's against the floor).

using PurrNet.Cheetah;
using UnityEngine;

public class GroundSensor : SimulatedIdentity
{
    public int touching, landings;
    public bool grounded;
    public float landingSpeed;

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other)
    {
        touching += 1;
        landings += 1;
        grounded = true;
    }

    [On<Events.Parted>]
    void OnTriggerExit(Collider other)
    {
        touching -= 1;
        grounded = touching > 0;
    }

    [On<Events.Touched>]
    void OnTouched(Events.Touched t)
    {
        if (t.trigger && landingSpeed == 0)
            landingSpeed = t.relativeVelocity.magnitude;
    }
}
