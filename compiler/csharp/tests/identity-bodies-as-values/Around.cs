// The nearest body or wheel above an object and under it, and every one: as an identity is found.

using PurrNet.Cheetah;
using UnityEngine;

public class Around : SimulatedIdentity
{
    public Around above;
    public PurrRigidbody body;
    public PurrWheelCollider wheel;
    public int bodies, wheels;

    [Simulate]
    void Above()
    {
        above = GetComponentInParent<Around>();
        body = GetComponentInParent<PurrRigidbody>();
        wheel = GetComponentInParent<PurrWheelCollider>();
    }

    [Simulate]
    void Under() => body = GetComponentInChildren<PurrRigidbody>();

    [Simulate]
    void OthersUnder() => wheel = above.GetComponentInChildren<PurrWheelCollider>();

    [Simulate]
    void OthersAbove() => body = above.GetComponentInParent<PurrRigidbody>();

    [Simulate]
    void Every()
    {
        bodies = 0;
        foreach (var one in GetComponentsInParent<PurrRigidbody>())
            bodies++;
        foreach (var one in GetComponentsInChildren<PurrRigidbody>())
            bodies++;
        wheels = GetComponentsInChildren<PurrWheelCollider>().Length;
    }
}
