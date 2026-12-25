// The object's own 2D body, looked up by a test that isn't at the method's top (identity-looked-up-bodies is 3D's), and
// its mass, which is kept in the body's Weight: asked of the World and changed in an Edit beside the body's.

using PurrNet.Cheetah;
using UnityEngine;

public class Loose2D : SimulatedIdentity
{
    public int ticks;
    public float speed;
    public Vector2 at;

    [Simulate]
    void Weighed()
    {
        ticks++;
        if (TryGetComponent(out PurrRigidbody2D rb)) // expect: PCS0901
            rb.mass = 2;
    }

    [Simulate]
    void Asked()
    {
        ticks++;
        if (TryGetComponent<PurrRigidbody2D>(out var rb)) // expect: PCS0901
            speed = rb.mass;
    }

    [Simulate]
    void Pushed()
    {
        ticks++;
        var rb = GetComponent<PurrRigidbody2D>(); // expect: PCS0901
        if (rb != null)
        {
            rb.bodyType = RigidbodyType2D.Dynamic;
            rb.AddForce(Vector2.up * rb.mass); // expect: PCS0902
            rb.mass *= 2;
            at = rb.position;
        }
    }

    [Simulate]
    void Helped()
    {
        ticks++;
        if (TryGetComponent(out PurrRigidbody2D rb)) // expect: PCS0901
            Push(rb);
    }

    static void Push(PurrRigidbody2D of) => of.AddForce(Vector2.up);
}
