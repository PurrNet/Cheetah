using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using Transform = UnityEngine.Transform;

public class Gun : SimulatedIdentity
{
    public Transform muzzle;
    public GameObject spawnPoint;
    public List<Transform> waypoints;
    // One the simulation's code never names is Unity's own, as before: no part of the component
    public GameObject effects;
    public Health owner;
    public Vector3 at, ahead;
    public int count;
    public bool there;

    // Read: the Transform's members as a reference's are, the components by GetComponent
    [Simulate]
    void Reads()
    {
        at = muzzle.position; // expect: PCS0938
        ahead = muzzle.forward + muzzle.up;
        at += spawnPoint.transform.localPosition; // expect: PCS0938
        there = muzzle != null && spawnPoint;
        if (spawnPoint.GetComponent<Health>() != null) count += 1;
        if (muzzle.TryGetComponent(out Health health)) count += health.hp;
        count += waypoints.Count;
        foreach (var point in waypoints) at += point.position; // expect: PCS0938
    }

    // Changed: an Edit of that entity's Transform
    [Simulate]
    void Changes()
    {
        muzzle.localPosition = at; // expect: PCS0903 PCS0938
        muzzle.Rotate(0, 90, 0);
        spawnPoint.transform.position = at; // expect: PCS0903 PCS0938
    }

    // Kept, passed on, set, compared: an Entity
    [Simulate]
    void Keeps()
    {
        var above = transform.parent;
        if (above != null) at = above.position;
        Transform nearest = Nearest(muzzle, spawnPoint.transform);
        muzzle = nearest;
        spawnPoint = owner.gameObject;
        waypoints.Add(transform);
        if (muzzle.parent == spawnPoint.transform) count = 0; // expect: PCS0938
        if (muzzle.gameObject == spawnPoint) count = 1;
        if (count > 50) muzzle = null;
        if (Same(gameObject, spawnPoint)) count += 1;
    }

    static bool Same(GameObject a, GameObject b) => a == b;

    Transform Nearest(Transform a, Transform b) => (a.position - at).sqrMagnitude < (b.position - at).sqrMagnitude ? a : b; // expect: PCS0938

    // The hierarchy and the entity's end, through one
    [Simulate]
    void Ends()
    {
        if (count == 20) transform.SetParent(muzzle);
        if (count == 30) muzzle.SetParent(null); // expect: PCS0938
        if (count > 100) Destroy(spawnPoint);
    }
}
