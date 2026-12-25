// A trigger that lifts what's in it: each body that comes in is kept in a list (`other.GetComponentInParent<PurrRigidbody>()`, once), each
// that leaves is taken out, and each tick every body in the list is pushed up at 5 m/s² (ForceMode.Acceleration,
// which no mass divides). How many it holds is kept.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Updraft : SimulatedIdentity
{
    public float lift = 5f;
    public int holding, entered, left;
    List<PurrRigidbody> inside = new List<PurrRigidbody>();

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other)
    {
        PurrRigidbody rb = other.GetComponentInParent<PurrRigidbody>();
        if (rb != null && !inside.Contains(rb))
        {
            inside.Add(rb);
            entered += 1;
        }
    }

    [On<Events.Parted>]
    void OnTriggerExit(Collider other)
    {
        if (inside.Remove(other.GetComponentInParent<PurrRigidbody>()))
            left += 1;
    }

    [Simulate]
    void FixedUpdate()
    {
        foreach (PurrRigidbody rb in inside)
            rb.AddForce(Vector3.up * lift, ForceMode.Acceleration); // expect: PCS0938
        holding = inside.Count;
    }
}
