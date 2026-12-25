// A body whose own code makes its collider a trigger, or solid, on the tick its scene gave it, through a local of its own
// GetComponent<Collider2D>(), with what `isTrigger` reads before and after, and pulled by gravity from then. One stands
// on a floor and is made a trigger: its touch with the floor goes on, a trigger's now, so nothing is heard until it has
// fallen through and the floor leaves it. One falls as a trigger above a floor, is made solid before it gets there,
// and lands on it: a touch, and nothing comes into it or leaves. One, still, is a trigger half in its floor, which
// comes into it, and is made solid: the touch goes on, a solid one's, as it is pushed out onto the floor.

using PurrNet.Cheetah;
using UnityEngine;

public class Ghost : SimulatedIdentity
{
    public int turnAt, ticks, touches, partings, entered, left, touchedAt, partedAt, enteredAt, leftAt;
    public bool makeTrigger, before, after;
    public Vector2 place;
    PurrRigidbody2D rb;

    void Awake()
    {
        rb = GetComponent<PurrRigidbody2D>();
        rb.interpolation = RigidbodyInterpolation2D.Interpolate; // how Unity shows it between steps: the runner does that itself
    }

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        place = rb.position;
        if (ticks == turnAt)
        {
            var own = GetComponent<Collider2D>();
            before = own.isTrigger;
            own.isTrigger = makeTrigger;
            after = own.isTrigger;
            rb.gravityScale = 1;
        }
    }

    [On<Events.Touched2D>]
    void OnCollisionEnter2D(Collision2D collision)
    {
        touches += 1;
        touchedAt = ticks;
    }

    [On<Events.Parted2D>]
    void OnCollisionExit2D(Collision2D collision)
    {
        partings += 1;
        partedAt = ticks;
    }

    [On<Events.Touched2D>]
    void OnTriggerEnter2D(Collider2D other)
    {
        entered += 1;
        enteredAt = ticks;
    }

    [On<Events.Parted2D>]
    void OnTriggerExit2D(Collider2D other)
    {
        left += 1;
        leftAt = ticks;
    }
}
