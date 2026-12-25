// A ray along x into an array of hits the class keeps (`RaycastHit[] hits = new RaycastHit[4]`), read to the count the
// call returns: how many it met, and the nearest's distance and entity. And the same ray, given as a Ray, into an
// array of 2, which keeps the two nearest of the three it meets.

using PurrNet.Cheetah;
using UnityEngine;

public class Sensor : SimulatedIdentity
{
    public int met, kept;
    public float nearest = -1, second = -1;
    public Transform nearestIs;
    RaycastHit[] hits = new RaycastHit[4];
    RaycastHit[] two = new RaycastHit[2];

    [Simulate]
    void Look()
    {
        int n = Physics.RaycastNonAlloc(transform.position, Vector3.right, hits, 20f);
        met = n;
        nearest = -1;
        for (int i = 0; i < n; i++)
        {
            if (nearest < 0 || hits[i].distance < nearest)
            {
                nearest = hits[i].distance;
                nearestIs = hits[i].transform;
            }
        }
        kept = Physics.RaycastNonAlloc(new Ray(transform.position, Vector3.right), two, 20f, -1);
        second = kept > 1 ? Mathf.Max(two[0].distance, two[1].distance) : -1;
    }
}
