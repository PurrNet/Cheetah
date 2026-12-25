// Another object's PurrRigidbody, kept in a field, pushed by a method that asks the physics nothing: the push is given in the tick's own step,
// as Unity's FixedUpdate gives one, so the method runs before the step as one that pushes its own body does. Find meets
// the ball of 2 kilograms at (60, 0, 0) with an overlap and keeps its body; Pull pushes it by 2 at once, the first tick
// it has it; Watch, after the step, sees it moving (a meter a second) in the tick of the push, not the next.

using PurrNet.Cheetah;
using UnityEngine;

public class Tugger : SimulatedIdentity
{
    public PurrRigidbody target;
    public int pulls, watches, pushedAt, movingAt;
    public Vector3 moving;

    [Simulate]
    void Find()
    {
        if (target != null)
            return;
        foreach (var near in Physics.OverlapSphere(new Vector3(60, 0, 0), 0.5f))
            target = near.GetComponent<PurrRigidbody>();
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

    [Simulate, After(PurrNet.Cheetah.Game.Box3D.PhysicsStages.Step)]
    void Watch()
    {
        watches += 1;
        if (target == null || movingAt != 0)
            return;
        moving = target.linearVelocity;
        if (moving.x != 0)
            movingAt = watches;
    }
}
