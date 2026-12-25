// A ball over a floor, given at its first tick a material made in code, of no friction and a bounciness of 1, through
// a local: it bounces back up near where it fell from. Its highest after the bounce, kept.

using PurrNet.Cheetah;
using UnityEngine;

public class Bouncer : SimulatedIdentity
{
    public int ticks;
    public float bounciness, highest, lowest = 100;
    public bool bounced;

    [Simulate]
    void Bounce()
    {
        ticks += 1;
        var own = GetComponent<Collider2D>();
        if (ticks == 1)
        {
            var made = new PhysicsMaterial2D { friction = 0, bounciness = 1 };
            own.sharedMaterial = made;
        }
        bounciness = own.bounciness;
        var rb = GetComponent<PurrRigidbody2D>();
        if (rb.linearVelocityY > 0)
            bounced = true;
        if (bounced)
            highest = Mathf.Max(highest, rb.position.y);
        else
            lowest = Mathf.Min(lowest, rb.position.y);
    }
}
