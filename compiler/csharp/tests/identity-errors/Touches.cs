using PurrNet.Cheetah;
using UnityEngine;

// Unity's collision and trigger messages marked [On<T>]: the simulation sends OnCollisionEnter and OnCollisionExit,
// OnTriggerEnter and OnTriggerExit, each handed what Unity hands it, and their 2D forms, and the Stays under the mark of
// the touch they go on with: a Stay marked Local, of another event or [Simulate], or handed an event, is told how
// it is written; one handed something else, or an event, is told what Unity hands it; what a Collision has that
// the simulation's code can't reach is said, with what to write instead.
public class Touches : SimulatedIdentity
{
    public int seen;

    [On<Events.Touched>, Local]
    void OnTriggerStay(Collider other) => seen += 1; // expect: PCS0519

    [On<Events.Parted2D>]
    void OnCollisionStay2D(Collision2D collision) => seen += 1; // expect: PCS0519

    [Simulate]
    void OnCollisionStay(Collision collision) => seen += 1; // expect: PCS0519

    [On<Events.Touched2D>]
    void OnTriggerStay2D(Events.Touched2D touched) => seen += 1; // expect: PCS0519

    [On<Events.Parted>]
    void OnCollisionExit(Collider other) => seen += 1; // expect: PCS0519

    [On<Events.EarlySpawned>]
    void OnTriggerExit(Events.EarlySpawned spawned) => seen += 1; // expect: PCS0519

    [On<Events.Touched>]
    void OnCollisionEnter(Collision collision)
    {
        var body = collision.thisRigidbody; // expect: PCS0533
        // (and nothing more of the local it gave: its type and its test against null are a Rigidbody's)
        if (body != null)
            body.AddForce(Vector3.up);
        ContactPoint[] points = collision.contacts;
        collision.GetContacts(points); // expect: PCS0533
        seen += points.Length;
    }
}
