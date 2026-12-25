// Unity's Rigidbody2D is the entity's Box2D body (Lowerer.Unity.Physics2D.cs): what it doesn't carry is said, with why
// and what to write, each once.

using PurrNet.Cheetah;
using UnityEngine;

public class Asks2D : SimulatedIdentity
{
    public int hp;
    public float turned;
    public Asks2D target;
    public PurrRigidbody2D sled;
    public RigidbodyType2D kind; // expect: PCS0300

    [Simulate]
    void Automatic() => GetComponent<PurrRigidbody2D>().useAutoMass = false; // expect: PCS0533

    [Simulate]
    void Heavier() => turned = (GetComponent<PurrRigidbody2D>().mass = 2) + 1; // expect: PCS0533

    [Simulate]
    void Centered() => GetComponent<PurrRigidbody2D>().centerOfMass = Vector2.zero; // expect: PCS0533

    // Another object's body as the tick started, sent to a place: the one it is now is sent
    [Simulate]
    void Moved() => target.GetComponent<PurrRigidbody2D>().Previous().MovePosition(Vector2.up); // expect: PCS0528

    [Simulate]
    void Modes()
    {
        var rb = GetComponent<PurrRigidbody2D>();
        rb.AddForce(Vector2.up, hp > 0 ? ForceMode2D.Impulse : ForceMode2D.Force); // expect: PCS0533
    }

    [Simulate]
    void Chained()
    {
        var rb = GetComponent<PurrRigidbody2D>();
#pragma warning disable CS0618
        hp = (rb.isKinematic = false) ? 1 : 0; // expect: PCS0533
#pragma warning restore CS0618
    }

    [Simulate]
    void Turned()
    {
        var rb = GetComponent<PurrRigidbody2D>();
        turned = (rb.rotation = 30) + 1; // expect: PCS0533
    }

    [Simulate]
    void Wrapped()
    {
        var rb = GetComponent<PurrRigidbody2D>();
        rb.rotation %= 360; // expect: PCS0533
    }

    [Simulate]
    void Stepped()
    {
        var rb = GetComponent<PurrRigidbody2D>();
        rb.angularVelocity++; // expect: PCS0533
    }

    [Simulate]
    void Detected()
    {
        var rb = GetComponent<PurrRigidbody2D>();
        var mode = hp > 0 ? CollisionDetectionMode2D.Continuous : CollisionDetectionMode2D.Discrete; // expect: PCS0200
        rb.collisionDetectionMode = mode; // expect: PCS0533
    }

    // Another object's Rigidbody2D is a reference to its entity, changed in a statement of its own and tested
    // against null (Lowerer.Unity.Physics.Kept.cs)
    [Simulate]
    void Others() => hp = (target.GetComponent<PurrRigidbody2D>().gravityScale = 0) > 0 ? 1 : 0; // expect: PCS0528

    // ...and as the tick started, which can't be changed at all: its mass, its other values, a push
    [Simulate]
    void Before() => sled.Previous().mass = 2; // expect: PCS0528

    [Simulate]
    void Stopped() => sled.Previous().linearVelocity = Vector2.zero; // expect: PCS0528

    [Simulate]
    void PushedBefore() => sled.Previous().AddForce(Vector2.up); // expect: PCS0528

    [Simulate]
    void Tried()
    {
        if (target.TryGetComponent(out PurrRigidbody2D body)) hp += 1;
        PurrRigidbody2D kept;
        if (target.TryGetComponent(out kept)) hp += 1; // expect: PCS0504
    }

    [On<Events.Touched2D>]
    void OnCollisionEnter2D(Collider2D other) => hp += 1; // expect: PCS0519

    // ...and a method that uses its own, called for another object: that object's body, handed in an Edit
    [Simulate]
    void KicksOther() => target.Kick();

    public void Kick() => GetComponent<PurrRigidbody2D>().AddForce(Vector2.up, ForceMode2D.Impulse);
}
