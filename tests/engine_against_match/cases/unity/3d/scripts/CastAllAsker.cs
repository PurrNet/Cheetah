using PurrNet.Cheetah;
using UnityEngine;

// All a sphere meets on its way
public class CastAllAsker : SimulatedIdentity
{
    public int count;
    public float nearest, farthest, sum;

    [Simulate]
    void FixedUpdate()
    {
        RaycastHit[] hits = Physics.SphereCastAll(transform.position, 0.3f, Vector3.right, 100f);
        count = hits.Length;
        nearest = 1000;
        farthest = -1;
        sum = 0;
        foreach (RaycastHit hit in hits)
        {
            nearest = Mathf.Min(nearest, hit.distance);
            farthest = Mathf.Max(farthest, hit.distance);
            sum += hit.distance;
        }
    }
}
