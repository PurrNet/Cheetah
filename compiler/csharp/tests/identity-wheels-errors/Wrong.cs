// What a wheel's code can't say in simulated code, each with what to write.

using PurrNet.Cheetah;
using UnityEngine;

public class Wrong : SimulatedIdentity
{
    public PurrWheelCollider wheel;
    public WheelCollider unitys; // expect: PCS0533
    public float speed;
    public bool on;
    public Vector3 at;
    public LayerMask layers;

    // Unity's own, which the match doesn't have
    [Simulate]
    void Unitys()
    {
        var mine = GetComponent<WheelCollider>(); // expect: PCS0510
    }

    [Simulate]
    void Unknown()
    {
        speed = unitys.rpm; // (said at the field)
        foreach (var one in FindObjectsByType<WheelCollider>(FindObjectsSortMode.None)) // expect: PCS0510
            speed += 1;
    }

    // What a Collider has and a wheel does nothing with
    [Simulate]
    void Collider()
    {
        wheel.isTrigger = true; // expect: PCS0533
        wheel.includeLayers = layers; // expect: PCS0533
        wheel.layerOverridePriority = 1; // expect: PCS0533
        wheel.contactOffset = 0.1f; // expect: PCS0533
        at = wheel.ClosestPoint(at); // expect: PCS0533
        on = wheel.providesContacts; // expect: PCS0533
    }

    [Simulate]
    void Shown() => wheel.wheelMesh.position = at; // expect: PCS0533 PCS0903

    [Simulate]
    void Made()
    {
        var made = new PurrWheelCollider(); // expect: PCS0533
    }

    // Set in a statement of its own, all at once
    [Simulate]
    void Inside()
    {
        wheel.excludeLayers |= 1 << 3; // expect: PCS0533
        wheel.GetWorldPose(quat: out var turned, pos: out at); // expect: PCS0533 PCS0902
        wheel.Previous().motorTorque = 3; // expect: PCS0528
    }

    // What a machine shows reads the match's wheel and changes nothing of it
    [View]
    void Shows(PurrWheelCollider mine)
    {
        mine.motorTorque = 3; // expect: PCS0553
    }
}
