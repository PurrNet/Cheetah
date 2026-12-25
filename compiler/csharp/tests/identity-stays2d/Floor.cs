// The floor: it hears a Stay of each body resting on it while the body is awake, as Unity's static collider does.

using PurrNet.Cheetah;
using UnityEngine;

public class Floor : SimulatedIdentity
{
    public int stays;

    [On<Events.Touched2D>]
    void OnCollisionStay2D(Collision2D collision) => stays += 1;
}
