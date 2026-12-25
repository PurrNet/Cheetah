// Another object's Rigidbody2D pushed at a point: the body an overlap met (its collider's attachedRigidbody), kept in a
// field, kicked once at its side, as a push of the object's own is. The box is a kilogram at rest at (32, 0): (0, 10)
// at once half a meter along x from its middle sends it 10 m/s up, turning 30 rad/s.

using PurrNet.Cheetah;
using UnityEngine;

public class Kicker : SimulatedIdentity
{
    public bool kicked;
    public PurrRigidbody2D target;

    [Simulate]
    void Kick()
    {
        if (target == null)
        {
            foreach (var near in Physics2D.OverlapCircleAll(new Vector2(32, 0), 0.25f))
            {
                var body = near.GetComponentInParent<PurrRigidbody2D>();
                if (body != null)
                    target = body;
            }
            return;
        }
        if (!kicked)
        {
            target.AddForceAtPosition(new Vector2(0, 10), new Vector2(32.5f, 0), ForceMode2D.Impulse);
            kicked = true;
        }
    }
}
