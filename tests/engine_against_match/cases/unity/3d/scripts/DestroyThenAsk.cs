using PurrNet.Cheetah;
using UnityEngine;

// Ends a box at a tick, and counts the rays that met it
public class DestroyThenAsk : SimulatedIdentity
{
    public GameObject target;
    public bool off;
    public int ticks, hits;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == 20)
        {
            if (off) target.SetActive(false);
            else Destroy(target);
        }
        if (Physics.Raycast(transform.position, Vector3.right, 100f)) hits++;
    }
}
