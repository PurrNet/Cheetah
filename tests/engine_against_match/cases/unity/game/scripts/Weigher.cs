using PurrNet.Cheetah;
using UnityEngine;

// Gives an animator's second layer its weight
public class Weigher : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == 25) GetComponent<PurrAnimator>().SetLayerWeight(1, 1);
    }
}
