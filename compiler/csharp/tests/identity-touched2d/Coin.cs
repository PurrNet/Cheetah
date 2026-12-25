// A coin: a 2D trigger the ball falls through. It hears the ball come in, once, and gives it a meter a second along x
// through the ball's own Rigidbody2D (`t.collider.GetComponentInParent<PurrRigidbody2D>()`); the collider's tag and
// the object's class are read as Unity's are. It hears the ball leave, once.

using PurrNet.Cheetah;
using UnityEngine;

public class Coin : SimulatedIdentity
{
    public int entered, left, byPlayer;
    public bool byBall;

    [On<Events.Touched2D>]
    void OnTouched2D(Events.Touched2D t)
    {
        if (!t.trigger) return;
        entered += 1;
        if (t.collider.CompareTag("Player"))
            byPlayer += 1;
        if (t.other.GetComponent<Ball>() != null)
            byBall = true;
        var body = t.collider.GetComponentInParent<PurrRigidbody2D>();
        if (body != null)
            body.linearVelocity += Vector2.right;
    }

    [On<Events.Parted2D>]
    void OnParted2D(Events.Parted2D p)
    {
        if (p.trigger)
            left += 1;
    }
}
