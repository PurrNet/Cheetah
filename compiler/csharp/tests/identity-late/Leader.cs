using PurrNet.Cheetah;
using UnityEngine;

public class Leader : SimulatedIdentity
{
    public float x;
    public int updateAt, fixedAt;

    [Simulate]
    void Update(ref Stamps stamps)
    {
        x += 1;
        stamps.next += 1;
        updateAt = stamps.next;
    }

    [Simulate]
    void FixedUpdate(ref Stamps stamps)
    {
        stamps.next += 1;
        fixedAt = stamps.next;
    }
}
