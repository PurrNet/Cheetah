using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

// Keeps the nearest that is on in a field, by LINQ
public class Chooses : SimulatedIdentity
{
    public List<Transform> prey;
    public Vector3 at;
    Transform nearest;

    [Simulate]
    void FixedUpdate()
    {
        nearest = prey.Where(p => p.gameObject.activeSelf).OrderBy(p => (p.position - transform.position).sqrMagnitude).FirstOrDefault();
        if (nearest != null) at = nearest.position;
    }
}
