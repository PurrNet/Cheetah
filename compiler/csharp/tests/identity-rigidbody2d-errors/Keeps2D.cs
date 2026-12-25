using PurrNet.Cheetah;
using UnityEngine;

// A Rigidbody2D kept in a field (Lowerer.Unity.Physics.Kept.cs), as a Rigidbody is: the entity's own where every
// assignment is the object's own GetComponent, refused where the Inspector may give it another object's, and kept on
// a line of its own
public class Keeps2D : SimulatedIdentity
{
    public int hp;
    public PurrRigidbody2D shown;
    PurrRigidbody2D own;

    void Start()
    {
        if (shown == null) shown = GetComponent<PurrRigidbody2D>();
        own = GetComponent<PurrRigidbody2D>();
    }

    [Simulate]
    void Pushed() => shown.AddForce(Vector2.up); // expect: PCS0533

    [Simulate]
    void Again() => hp = (own = GetComponent<PurrRigidbody2D>()) != null ? 1 : 0; // expect: PCS0533
}
