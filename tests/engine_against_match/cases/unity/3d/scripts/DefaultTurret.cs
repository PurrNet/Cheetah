using PurrNet.Cheetah;
using UnityEngine;

// The same as Turret, as the compiler says to write it
public class DefaultTurret : SimulatedIdentity
{
    public float reach = 8, turning = 90;
    public bool sees;

    [Simulate]
    void FixedUpdate()
    {
        sees = false;
        PurrRigidbody nearest = default;
        float best = reach;
        foreach (Collider it in Physics.OverlapSphere(transform.position, reach))
        {
            PurrRigidbody body = it.GetComponent<PurrRigidbody>();
            if (body == null) continue;
            float away = Vector3.Distance(transform.position, body.position);
            if (away >= best) continue;
            best = away;
            nearest = body;
        }
        if (nearest == null) return;
        Vector3 to = nearest.position - transform.position;
        if (!Physics.Raycast(transform.position, to, out RaycastHit hit, reach) || hit.transform != nearest.transform) return;
        sees = true;
        transform.rotation = Quaternion.RotateTowards(transform.rotation, Quaternion.LookRotation(to), turning * Match.deltaTime);
    }
}
