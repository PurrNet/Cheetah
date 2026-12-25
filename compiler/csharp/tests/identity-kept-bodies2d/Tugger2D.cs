// Another object's Rigidbody2D pushed by a method that asks the physics nothing: the push is given in the tick's own
// step, as Unity's FixedUpdate gives one, so the method runs before the step as one that pushes its own body does. Find
// meets the box of 2 kilograms at (60, 0) with an overlap and keeps its body; Pull pushes it by 2 at once, the first
// tick it has it; Watch, after the step, sees it moving (a meter a second) in the tick of the push, not the next.

using PurrNet.Cheetah;
using UnityEngine;

public class Tugger2D : SimulatedIdentity
{
    public PurrRigidbody2D target;
    public int pulls, watches, pushedAt, movingAt;
    public Vector2 moving;

    [Simulate]
    void Find()
    {
        if (target != null)
            return;
        var near = Physics2D.OverlapCircle(new Vector2(60, 0), 0.25f);
        if (near != null)
            target = near.GetComponentInParent<PurrRigidbody2D>();
    }

    [Simulate]
    void Pull()
    {
        pulls += 1;
        if (target == null || pushedAt != 0)
            return;
        target.AddForce(Vector2.right * 2, ForceMode2D.Impulse);
        pushedAt = pulls;
    }

    [Simulate, After(PurrNet.Cheetah.Game.Box2D.PhysicsStages.Step)]
    void Watch()
    {
        watches += 1;
        if (target == null || movingAt != 0)
            return;
        moving = target.velocity;
        if (moving.x != 0)
            movingAt = watches;
    }
}
