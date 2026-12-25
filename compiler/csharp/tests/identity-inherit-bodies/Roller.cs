using PurrNet.Cheetah;
using UnityEngine;

// A class whose simulated code reads and pushes its object's Rigidbody
public class Roller : SimulatedIdentity
{
    public float speed;
    public int rolls;

    [Simulate]
    void Roll()
    {
        var body = GetComponent<PurrRigidbody>();
        body.AddForce(Vector3.forward * Push());
        speed = body.linearVelocity.magnitude;
        rolls++;
    }

    protected virtual float Push() => 1f;
}
