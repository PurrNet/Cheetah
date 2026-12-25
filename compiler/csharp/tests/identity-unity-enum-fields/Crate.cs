using PurrNet.Cheetah;
using UnityEngine;

// Unity's enums the simulation holds as Unity's numbers, in fields set in the Inspector: their facts say "number", as
// Unity saves an enum, and the bake writes the number (a prefab's `locks: 5` is `locks = 5`). Purr has no enum of
// their names for the bake to write a member of.
public class Crate : SimulatedIdentity
{
    public RigidbodyConstraints2D locks = RigidbodyConstraints2D.FreezeRotation;
    public TouchPhase waitFor = TouchPhase.Ended;
    public int frozenX;

    [Simulate] public void OnTick()
    {
        if ((locks & RigidbodyConstraints2D.FreezePositionX) != 0) frozenX += 1;
    }
}
