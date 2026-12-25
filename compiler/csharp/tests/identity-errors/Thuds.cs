using PurrNet.Cheetah;
using UnityEngine;

// A touch message this machine shows ([On<T>, Local]) runs at its frame, after the ticks: what the step that found the
// touch had of the two (how fast, where) is gone by then, and is read in the simulation's own [On<T>] method instead.
public class Thuds : SimulatedIdentity
{
    [Local] public float shake;

    [On<Events.Touched>, Local]
    void OnCollisionEnter(Collision collision) => shake = collision.relativeVelocity.magnitude; // expect: PCS0533

    // ...nor another object's components, tag or place, which are the match's as it is now
    [On<Events.Touched>, Local]
    void OnTriggerEnter(Collider other) // expect: PCS0533
    {
        if (other.CompareTag("Player"))
            shake = 1;
    }
}
