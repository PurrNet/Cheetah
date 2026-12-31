using PurrNet.Cheetah;
using UnityEngine;

// The searches that find what is off too
public class OffSearcher : SimulatedIdentity
{
    public int children, looped, under, on, all, ticks;
    public bool found, deep, active;
    public Vector3 childAt, plainAt;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        children = transform.childCount;
        looped = 0;
        foreach (Transform child in transform) looped += child.childCount + 1;
        under = GetComponentsInChildren<Named>(true).Length;
        on = GetComponentsInChildren<Named>().Length;
        all = FindObjectsByType<Named>(FindObjectsInactive.Include, FindObjectsSortMode.None).Length;
        Transform child0 = transform.Find("Child");
        found = child0 != null;
        if (found) childAt = child0.position;
        Transform plain = transform.Find("Plain/Deep");
        deep = plain != null;
        if (deep) plainAt = plain.position;
    }
}
