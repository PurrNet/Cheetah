using PurrNet.Cheetah;
using UnityEngine;

// All a ray meets: how many, the nearest and the farthest, and their distances' sum
public class RayAllAsker : SimulatedIdentity
{
    public int count;
    public float nearest, farthest, sum, first;

    [Simulate]
    void FixedUpdate()
    {
        RaycastHit[] hits = Physics.RaycastAll(transform.position, Vector3.right, 100f);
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
        first = count > 0 ? hits[0].distance : -1;
    }
}
