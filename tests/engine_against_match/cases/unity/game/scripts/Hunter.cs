using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

// Finds the nearest of a list that is on, by LINQ
public class Hunter : SimulatedIdentity
{
    public List<Transform> prey;
    public Vector3 at;

    [Simulate]
    void FixedUpdate()
    {
        Transform nearest = prey.Where(p => p.gameObject.activeSelf).OrderBy(p => (p.position - transform.position).sqrMagnitude).FirstOrDefault();
        if (nearest != null) at = nearest.position;
    }
}
