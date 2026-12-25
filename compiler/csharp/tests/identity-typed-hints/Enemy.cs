using PurrNet.Cheetah;
using UnityEngine;

public class Enemy : SimulatedIdentity
{
    public float speed = 1;
    public Enemy rival;

    [Simulate]
    void Walk()
    {
        transform.localPosition += Vector3.forward * speed * Match.deltaTime;
    }

    // Its own class through a reference: one of its own entities for sure
    [Simulate]
    void Envy()
    {
        if (rival == null) return; // expect: PCS0902
        speed = rival.speed + 1; // expect: PCS0902
    }

    // ...and through a local of its class, whatever the local was given
    [Simulate]
    void Chase()
    {
        var ahead = rival;
        if (ahead != null) speed = ahead.speed; // expect: PCS0902 PCS0902
    }
}
