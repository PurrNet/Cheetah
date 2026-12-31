using PurrNet.Cheetah;
using UnityEngine;

// Physics.defaultMaxAngularSpeed is what a body has when it's made, so a line that comes after one is made would reach that one too
public class Spins : SimulatedIdentity
{
    public Wanted prefab;
    public PurrRigidbody body;

    [Simulate]
    void After()
    {
        Physics.defaultMaxAngularSpeed = 10;
        Instantiate(prefab);
        Physics.defaultMaxAngularSpeed = 20; // expect: PCS0533
    }

    [Simulate]
    void InALoop()
    {
        for (int i = 0; i < 3; i++)
        {
            Physics.defaultMaxAngularSpeed = 10 * i; // expect: PCS0533
            Instantiate(prefab);
        }
    }

    [Simulate]
    void InACall() => body.maxAngularVelocity = Mathf.Max(5, Physics.defaultMaxAngularSpeed = 10); // expect: PCS0533
}
