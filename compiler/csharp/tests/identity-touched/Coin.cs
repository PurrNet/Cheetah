// A coin: a trigger the ball falls through. It hears the ball come in, once, and gives it a meter a second along x
// through the ball's own Rigidbody (`t.collider.GetComponentInParent<PurrRigidbody>()`); the collider's tag and the object's class are
// read as Unity's are. It hears the ball leave, once. The floor never touches it: a trigger hears only what comes in.

using PurrNet.Cheetah;
using UnityEngine;

public class Coin : SimulatedIdentity
{
    public int entered, left, byPlayer;
    public bool byBall;

    [On<Events.Touched>]
    void OnTouched(Events.Touched t)
    {
        if (!t.trigger) return;
        entered += 1;
        if (t.collider.CompareTag("Player"))
            byPlayer += 1;
        if (t.other.GetComponent<Ball>() != null)
            byBall = true;
        var body = t.collider.GetComponentInParent<PurrRigidbody>();
        if (body != null)
            body.AddForce(Vector3.right, ForceMode.VelocityChange);
    }

    [On<Events.Parted>]
    void OnParted(Events.Parted p)
    {
        if (p.trigger)
            left += 1;
    }
}
