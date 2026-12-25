// Another object's Rigidbody pushed by a method that asks the physics nothing: the push is given in the tick's own step,
// as Unity's FixedUpdate gives one, so the method runs before the step as one that pushes its own body does. Find meets
// the ball of 2 kilograms at (60, 0, 0) with an overlap and keeps its body; Pull pushes it by 2 at once, the first tick
// it has it; Watch, after the step, sees it moving (a meter a second) in the tick of the push, not the next. Lift, after
// every other method (Stages.Tick), pushes it up by 2 at once in the tick after Watch saw it moving: as it pushes a
// body, it is before the step and after every method but those after the step (Watch), so Watch sees it rising in the
// tick of that push too.

using PurrNet.Cheetah;
using UnityEngine;

public class Tugger : SimulatedIdentity
{
    public PurrRigidbody target;
    public int pulls, watches, pushedAt, movingAt;
    public Vector3 moving;
    public int lifts, liftedAt, risingAt;

    [Simulate]
    void Find()
    {
        if (target != null)
            return;
        foreach (var near in Physics.OverlapSphere(new Vector3(60, 0, 0), 0.5f))
            target = near.GetComponentInParent<PurrRigidbody>();
    }

    [Simulate]
    void Pull()
    {
        pulls += 1;
        if (target == null || pushedAt != 0)
            return;
        target.AddForce(Vector3.right * 2, ForceMode.Impulse);
        pushedAt = pulls;
    }

    [Simulate, After(Stages.Tick)]
    void Lift()
    {
        lifts += 1;
        if (target == null || movingAt == 0 || liftedAt != 0)
            return;
        target.AddForce(Vector3.up * 2, ForceMode.Impulse);
        liftedAt = lifts;
    }

    [Simulate, After(PurrNet.Cheetah.Game.Box3D.PhysicsStages.Step)]
    void Watch()
    {
        watches += 1;
        if (target == null)
            return;
        if (liftedAt != 0 && risingAt == 0 && target.linearVelocity.y != 0)
            risingAt = watches;
        if (movingAt != 0)
            return;
        moving = target.linearVelocity;
        if (moving.x != 0)
            movingAt = watches;
    }
}
