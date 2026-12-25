using PurrNet.Cheetah;
using UnityEngine;

// A Rigidbody kept in a field (Lowerer.Unity.Physics.Kept.cs): the entity's own where every assignment is the object's
// own GetComponent, refused where the Inspector may give it another object's, and kept on a line of its own
public class Keeps : SimulatedIdentity
{
    public int hp;
    public PurrRigidbody shown;
    PurrRigidbody own;

    void Start()
    {
        if (shown == null) shown = GetComponent<PurrRigidbody>();
        own = GetComponent<PurrRigidbody>();
    }

    [Simulate]
    void Pushed() => shown.AddForce(Vector3.up); // expect: PCS0533

    [Simulate]
    void Again() => hp = (own = GetComponent<PurrRigidbody>()) != null ? 1 : 0; // expect: PCS0533

    [Simulate]
    void Forward(PurrRigidbody body) => Replace(ref body); // expect: PCS0527

    static void Replace(ref PurrRigidbody body) { }

    [Simulate]
    void Empty()
    {
        PurrRigidbody ahead = null; // expect: PCS0103
        PurrRigidbody2D other = null; // expect: PCS0103
        if (ahead != null || other != null) hp++;
    }
}
