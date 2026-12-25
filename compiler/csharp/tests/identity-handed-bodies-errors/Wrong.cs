// What a method isn't handed as a parameter, each with what to write: a body `out`; a joint, a collider and the
// Transform, which are asked for in the method; Unity's own Rigidbody, which the match has none of; an Animator,
// which is this machine's; Unity's CharacterController in a [View], which the match
// doesn't move there (a [View] is handed the body: ../identity-views).

using PurrNet.Cheetah;
using UnityEngine;

public class Wrong : SimulatedIdentity
{
    public int ticks;

    [Simulate] void Out(out PurrRigidbody rb) { rb = null; } // expect: PCS0028
    [Simulate] void Hinge(PurrHingeJoint hinge) { ticks++; } // expect: PCS0017
    [Simulate] void Flat(PurrHingeJoint2D hinge) { ticks++; } // expect: PCS0017
    [Simulate] void Box(Collider box) { ticks++; } // expect: PCS0017
    [Simulate] void Place(Transform place) { ticks++; } // expect: PCS0017
    [Simulate] void Unitys(Rigidbody body) { ticks++; } // expect: PCS0533
    [Simulate] void Animated(Animator animator) { ticks++; } // expect: PCS0017
    [View] void Show(CharacterController walker) { } // expect: PCS0553
}

public static class Statics
{
    [Simulate] static void Out(out PurrRigidbody rb) { rb = null; } // expect: PCS0028
    [View] static void Push(Wrong mine, PurrRigidbody rb) => rb.AddForce(Vector3.up); // expect: PCS0553
    [View, Native] static void Force(PurrRigidbody rb) => rb.AddForce(Vector3.up); // expect: PCS0553
    [On<Events.Spawned>, Local] static void Change(PurrRigidbody rb) => rb.mass = 2; // expect: PCS0553
    [On<Events.Connected>, Local] static void Invalid(PurrRigidbody rb) { } // expect: PCS0531
    [View] static void Move(Wrong mine, CharacterController controller) { } // expect: PCS0553
}
