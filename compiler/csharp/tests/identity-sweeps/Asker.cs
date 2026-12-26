// Another object's body, reached through what a ray met
using PurrNet.Cheetah;
using UnityEngine;

public class Asker : SimulatedIdentity
{
    public int ticks;
    public float distance;

    [Simulate]
    void Ask()
    {
        ticks += 1;
        if (ticks != 2 || !Physics.Raycast(new Vector3(-5, 0, 100), Vector3.right, out RaycastHit seen, 20f))
            return;
        var other = seen.transform.GetComponent<PurrRigidbody>();
        if (other != null && other.SweepTest(Vector3.right, out var hit, 20f, QueryTriggerInteraction.Ignore))
            distance = hit.distance; // 4: the ball's front at 0.5, the wall's face at 4.5
    }
}
