using PurrNet.Cheetah;
using UnityEngine;

// Counts its bumps, though the message is written with the 2D physics' Collision2D, which Unity never hands the 3D
// OnCollisionEnter.
public class Bumper : SimulatedIdentity
{
    public int bumps;

    void OnCollisionEnter(Collision2D hit)
    {
        bumps += 1;
    }
}
