// Unity's 2D collision and trigger messages marked [On<T>, Local] (Lowerer.Unity.Physics2D.Messages.cs, TouchLocal), as
// 3D's are (identity-errors, Thuds.cs).

using PurrNet.Cheetah;
using UnityEngine;

// A touch message this machine shows ([On<T>, Local]) runs at its frame, after the ticks: what the step that found the
// touch had of the two is gone by then, and another object is the match's as it is now
public class Thuds2D : SimulatedIdentity
{
    [Local] public float shake;

    [On<Events.Touched2D>, Local]
    void OnCollisionEnter2D(Collision2D collision) => shake = collision.relativeVelocity.magnitude; // expect: PCS0533

    [On<Events.Touched2D>, Local]
    void OnTriggerEnter2D(Collider2D other) // expect: PCS0533
    {
        if (other.CompareTag("Player"))
            shake = 1;
    }
}
