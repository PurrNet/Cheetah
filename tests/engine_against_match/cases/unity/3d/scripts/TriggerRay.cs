using PurrNet.Cheetah;
using UnityEngine;

// A ray with each QueryTriggerInteraction: 0 UseGlobal, 1 Ignore, 2 Collide
public class TriggerRay : SimulatedIdentity
{
    public int how;
    public float distance;

    [Simulate]
    void FixedUpdate()
    {
        RaycastHit hit;
        bool met;
        if (how == 0) met = Physics.Raycast(transform.position, Vector3.right, out hit, 100f, Physics.DefaultRaycastLayers, QueryTriggerInteraction.UseGlobal);
        else if (how == 1) met = Physics.Raycast(transform.position, Vector3.right, out hit, 100f, Physics.DefaultRaycastLayers, QueryTriggerInteraction.Ignore);
        else met = Physics.Raycast(transform.position, Vector3.right, out hit, 100f, Physics.DefaultRaycastLayers, QueryTriggerInteraction.Collide);
        distance = met ? hit.distance : -1;
    }
}
