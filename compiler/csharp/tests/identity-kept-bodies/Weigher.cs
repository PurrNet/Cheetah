// Another object's Rigidbody read as the tick started: `target.Previous()`. Find keeps the box of 7 kilograms at
// (70, 0, 0), at rest. Shove, the first tick after, sets its velocity to 3 meters a second along y, through the
// reference: ordered after Find alone, it is still before the step, so the box moves in that tick's step. Weigh runs
// after Shove in the same tick and reads the box through `.Previous()` alone: what the tick started with, the box at
// rest at (70, 0, 0), whatever Shove wrote, and from the next tick the 3 Shove gave. It reads nothing of another's
// body as it is now, so the damping it gives the box once is put off to its end and the method runs across threads,
// where one that read `target.linearVelocity` would keep to one (PCS0902, Pusher).

using PurrNet.Cheetah;
using UnityEngine;

public class Weigher : SimulatedIdentity
{
    public PurrRigidbody target;
    public int shoves, weighs, shovedAt, missing, untried;
    public float weight, tried;
    public bool damped;
    public Vector3 before, place, triedBefore, foundBefore;
    public Quaternion turned;

    [Simulate]
    void Find()
    {
        if (target != null)
            return;
        foreach (var near in Physics.OverlapSphere(new Vector3(70, 0, 0), 0.5f))
            target = near.GetComponentInParent<PurrRigidbody>();
    }

    [Simulate, After(nameof(Find))]
    void Shove()
    {
        shoves += 1;
        if (target == null || shovedAt != 0)
            return;
        target.linearVelocity = new Vector3(0, 3, 0);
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
        weight = target.Previous().mass;
        before = target.Previous().linearVelocity;
        place = target.Previous().position;
        turned = target.Previous().rotation;
        if (!damped)
        {
            target.linearDamping = 0.25f;
            damped = true;
        }
    }

    // The same body by `TryGetComponent` on the object that has it, now and as the tick started; and an object with none
    [Simulate, After(nameof(Shove))]
    void Try()
    {
        if (target == null) return;
        if (target.transform.TryGetComponent(out PurrRigidbody body)) tried = body.linearVelocity.y;
        if (target.Previous().TryGetComponent(out PurrRigidbody was)) triedBefore = was.linearVelocity;
        var found = target.Previous().GetComponent<PurrRigidbody>();
        if (found != null) foundBefore = found.linearVelocity;
        if (!transform.TryGetComponent(out PurrRigidbody _)) untried += 1; // expect: PCS0901
    }
}
