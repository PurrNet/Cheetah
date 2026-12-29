// What of a new object's body the lines right after its Instantiate can't set: a push, which is a step's, a value that
// depends on what the prefab has, or one worked out by code. Each is told where it is written
using PurrNet.Cheetah;
using UnityEngine;

public class MadeBody : SimulatedIdentity
{
    public GameObject prefab;
    public PurrRigidbody body;

    [Simulate]
    void Pushed()
    {
        body = Instantiate(prefab).GetComponent<PurrRigidbody>();
        body.AddForce(Vector3.up, ForceMode.Impulse); // expect: PCS0524
    }

    // Unity stops a body made kinematic, and not one that was: which it is, the prefab says
    [Simulate]
    void Stopped()
    {
        var made = Instantiate(prefab).GetComponent<PurrRigidbody>();
        made.linearVelocity = Vector3.up;
        made.isKinematic = true; // expect: PCS0524
    }

    [Simulate]
    void Worked()
    {
        var made = Instantiate(prefab).GetComponent<PurrRigidbody>();
        made.mass = Heavy(2); // expect: PCS0524
    }

    static float Heavy(float mass) => mass * 2;

    [Simulate]
    void Later()
    {
        var made = Instantiate(prefab).GetComponent<PurrRigidbody>();
        body = made;
        body.isKinematic = true; // expect: PCS0524
    }
}
