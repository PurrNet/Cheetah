// Another object's body, sent to a place and held, from code that isn't its own: each through a PurrRigidbody it keeps,
// one it finds with a query, or one a chain's `?.` asks for. The lift rises 5 cm a tick from its tenth tick to its
// nineteenth; the ball is put a meter up on its thirtieth, turned a quarter about y; the box at (0, 5, 8) is held in
// the air by its constraints from its second to its fortieth tick, and falls after, turning no more than it did.

using PurrNet.Cheetah;
using UnityEngine;

public class Lever : SimulatedIdentity
{
    public int ticks;
    public Slab slab;
    public Ball ball;
    public RigidbodyConstraints was, now;
    public bool frozen;
    private PurrRigidbody lift;

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        if (lift == null && slab != null)
            lift = slab.GetComponent<PurrRigidbody>();
        if (ticks >= 10 && ticks < 20 && lift != null)
            lift.MovePosition(lift.position + Vector3.up * 0.05f);
    }

    [Simulate]
    void Throw()
    {
        if (ticks != 30 || ball == null)
            return;
        ball.GetComponent<PurrRigidbody>()?.Move(new Vector3(4, 1.25f, 0), Quaternion.Euler(0, 90, 0));
    }

    [Simulate]
    void Hold()
    {
        if (ticks != 2 && ticks != 40)
            return;
        foreach (var found in Physics.OverlapSphere(new Vector3(0, 5, 8), 0.1f))
        {
            var held = found.GetComponentInParent<PurrRigidbody>();
            if (held == null)
                continue;
            if (ticks == 2)
            {
                was = held.constraints; // expect: PCS0902
                held.constraints = RigidbodyConstraints.FreezePosition;
                held.constraints |= RigidbodyConstraints.FreezeRotationX;
            }
            else
            {
                now = held.constraints; // expect: PCS0902
                held.constraints &= ~RigidbodyConstraints.FreezePosition;
                held.freezeRotation = true;
                // (set from themselves, inside a call: the turns', which are more than the one axis')
                held.constraints = (RigidbodyConstraints)Mathf.Max((int)held.constraints, (int)RigidbodyConstraints.FreezeRotationX);
            }
        }
    }

    [Simulate]
    void Look()
    {
        if (ticks != 45)
            return;
        foreach (var found in Physics.OverlapSphere(new Vector3(0, 5, 8), 1f))
        {
            var seen = found.GetComponentInParent<PurrRigidbody>();
            if (seen != null)
                frozen = seen.freezeRotation;
        }
    }
}
