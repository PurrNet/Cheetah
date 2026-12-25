// Another object's Rigidbody2D read as the tick started, as a Rigidbody is (identity-kept-bodies, Weigher). Find keeps
// the box of 5 kilograms at (100, 0), at rest and pulled by no gravity. Shove, the first tick after, gives it a gravity
// scale of 2, through the reference: ordered after Find alone, it is still before the step, so the box falls in that
// tick's step. Weigh runs after Shove in the same tick and reads the box through `.Previous()` alone: what the tick
// started with, the box at rest at (100, 0) with a gravity scale of 0, and from the next tick the 2 Shove gave. It
// reads nothing of another's body as it is now, so the damping it gives the box once is put off to its end and the
// method runs across threads. Measure reads the box's mass as the tick started, 5.

using PurrNet.Cheetah;
using UnityEngine;

public class Weigher2D : SimulatedIdentity
{
    public PurrRigidbody2D target;
    public int shoves, weighs, shovedAt, missing;
    public float weight, scale, turned;
    public bool damped;
    public float tried, triedBefore;
    public Vector2 before, place;

    [Simulate]
    void Find()
    {
        if (target != null)
            return;
        var near = Physics2D.OverlapCircle(new Vector2(100, 0), 0.25f);
        if (near != null)
            target = near.GetComponentInParent<PurrRigidbody2D>();
    }

    [Simulate, After(nameof(Find))]
    void Shove()
    {
        shoves += 1;
        if (target == null || shovedAt != 0)
            return;
        target.gravityScale = 2;
        shovedAt = shoves;
    }

    [Simulate, After(nameof(Shove))]
    void Weigh()
    {
        weighs += 1;
        if (target == null)
            return;
        // (a body the tick didn't start with has no values from then: none)
        if (target.Previous() == null)
        {
            missing += 1;
            return;
        }
        scale = target.Previous().gravityScale;
        before = target.Previous().linearVelocity;
        place = target.Previous().position;
        turned = target.Previous().rotation;
        if (!damped)
        {
            target.linearDamping = 0.25f;
            damped = true;
        }
    }

    // A Rigidbody2D's mass is its Weight's, or with Use Auto Mass what Box2D works out of its colliders, which asks the
    // physics (C): apart from the change above, so the method that asks it changes no body
    [Simulate, After(nameof(Shove))]
    void Measure()
    {
        if (target != null && target.Previous() != null)
            weight = target.Previous().mass;
    }

    // The same body by `TryGetComponent` on the object that has it, now and as the tick started
    [Simulate, After(nameof(Shove))]
    void Try()
    {
        if (target == null) return;
        if (target.TryGetComponent(out PurrRigidbody2D body)) tried = body.gravityScale;
        if (target.Previous().TryGetComponent(out PurrRigidbody2D was)) triedBefore = was.gravityScale;
    }
}
