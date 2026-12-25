// An object's own body named as a parameter of the method the simulation runs for it: what
// `var rb = GetComponent<PurrRigidbody>();` at the method's top is, the entity's Box3D.Body handed to the system, `mut`
// where the code changes it, and a component the class needs.

using PurrNet.Cheetah;
using UnityEngine;
using Unity.Mathematics;
using Box3D = PurrNet.Cheetah.Game.Box3D;

public class BounceOnSpace : SimulatedIdentity
{
    [Simulate]
    void Bounce(PurrRigidbody rb)
    {
        if (Input.GetKeyDown(KeyCode.Space))
            rb.AddForce(Vector3.up, ForceMode.Impulse);
    }

    public int state;
    static float mass;

    [Simulate] static void SetMass() { mass = 2; }
    [OnChanged(nameof(mass))]
    static void MassChanged(float oldValue, float value, PurrRigidbody rb)
    {
        if (value > oldValue) rb.mass = value;
    }

    [OnChanged(nameof(state))]
    static void StateChanged(int value, PurrRigidbody rb)
    {
        if (value > 0) rb.mass = value;
    }

    [Simulate]
    static void BounceEq(BounceOnSpace mine, PurrRigidbody rb)
    {
        if (Input.GetKeyDown(KeyCode.F))
        {
            rb.AddForce(Vector3.up * 10, ForceMode.Impulse);
            mine.state += 10;
        }
    }

    [Simulate, Before(Stages.Physics)]
    static void Raw(BounceOnSpace mine, ref Box3D.Body rb)
    {
        if (Input.GetKeyDown(KeyCode.F))
        {
            rb.impulse += new float3(0, 10, 0);
            mine.state += 10;
        }
    }
}
