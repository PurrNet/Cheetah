// Unity's 2D collision and trigger messages hear the Box2D package's touches (Lowerer.Unity.Physics2D.Messages.cs):
// what a Collision2D or a ContactPoint2D doesn't carry is said, with why and what to write, each once. What an
// [On<T>, Local] one can't read is Thuds2D.cs.

using PurrNet.Cheetah;
using UnityEngine;

public class Touches2D : SimulatedIdentity
{
    public int hp;
    public float rub;

    [On<Events.Touched2D>]
    void OnCollisionEnter2D(Collision2D collision)
    {
        if (collision.otherRigidbody != null) hp += 1; // expect: PCS0533
        hp += collision.GetContacts((ContactPoint2D[])null); // expect: PCS0533
        rub = collision.GetContact(0).tangentImpulse; // expect: PCS0533
        var made = new Collision2D(); // expect: PCS0533
    }
}
