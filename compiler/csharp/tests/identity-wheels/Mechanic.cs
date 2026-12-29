// The same members through a reference: a wheel another object has, one a class keeps of its own object, and one found.
// The spare is on an object twice the size of the trailer it is under, so a length set through it is twice that long.

using PurrNet.Cheetah;
using UnityEngine;

public class Mechanic : SimulatedIdentity
{
    public Corner beside;
    public PurrWheelCollider spare;
    PurrWheelCollider own;
    public float reach, was, pressed;
    public int wheels, parts;
    public bool carried, mine;
    public Vector3 at;
    PurrRigidbody holds;

    void Awake() => own = GetComponent<PurrWheelCollider>();

    [On<Events.EarlySpawned>]
    void Minds()
    {
        spare = beside.GetComponent<PurrWheelCollider>();
    }

    [Simulate]
    void Fix()
    {
        own.brakeTorque = 50;
        if (spare == null)
            return;
        reach = spare.radius + spare.suspensionDistance;
        was = spare.Previous().rpm;
        if (spare.Previous().GetGroundHit(out var hit))
            pressed = hit.force;
        spare.radius = 0.2f;
        spare.center = Vector3.down * 0.1f;
        spare.suspensionDistance -= 0.05f;
        spare.mass = 30;
        spare.forceAppPointDistance = 0.05f;
        spare.excludeLayers = LayerMask.GetMask("Water");
        spare.suspensionSpring = own.suspensionSpring;
        spare.enabled = true;
        spare.ConfigureVehicleSubsteps(5, 12, 15);
        spare.GetWorldPose(out at, out _);
        holds = spare.attachedRigidbody;
        carried = holds != null && holds == own.attachedRigidbody && holds.mass > 1;
        mine = GetComponentInParent<PurrRigidbody>() == holds;
    }

    [Simulate]
    void Find()
    {
        wheels = FindObjectsByType<PurrWheelCollider>(FindObjectsSortMode.None).Length; // expect: PCS0933
        parts = 0;
        foreach (var wheel in FindObjectsByType<PurrWheelCollider>(FindObjectsSortMode.None)) // expect: PCS0933
            if (wheel.attachedRigidbody != null)
                parts++;
        PurrWheelCollider first = FindFirstObjectByType<PurrWheelCollider>();
        if (first != null && first.GetComponent<Mechanic>() == null) // expect: PCS0902
            first.wheelDampingRate = 0.375f;
    }
}
