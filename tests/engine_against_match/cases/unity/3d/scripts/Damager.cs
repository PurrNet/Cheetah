using PurrNet.Cheetah;
using UnityEngine;

// Hurts each Listener in its reach
public class Damager : SimulatedIdentity
{
    public int hurt;

    [Simulate]
    void FixedUpdate()
    {
        hurt = 0;
        foreach (Collider hit in Physics.OverlapSphere(transform.position, 3))
        {
            Listener it = hit.GetComponent<Listener>();
            if (it != null) hurt += 10;
        }
    }
}
