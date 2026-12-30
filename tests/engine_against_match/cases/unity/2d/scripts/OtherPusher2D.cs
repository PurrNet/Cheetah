using PurrNet.Cheetah;
using UnityEngine;

// Pushes the bodies in its trigger, as a fan or a jump pad does
public class OtherPusher2D : SimulatedIdentity
{
    public Vector2 push = new Vector2(0, 15), kick;
    public int met;

    [On<Events.Touched2D>]
    void OnTriggerStay2D(Collider2D other)
    {
        PurrRigidbody2D rb = other.GetComponent<PurrRigidbody2D>();
        if (rb != null) rb.AddForce(push);
    }

    [On<Events.Touched2D>]
    void OnTriggerEnter2D(Collider2D other)
    {
        PurrRigidbody2D rb = other.GetComponent<PurrRigidbody2D>();
        if (rb == null) return;
        met++;
        rb.AddForce(kick, ForceMode2D.Impulse);
    }
}
