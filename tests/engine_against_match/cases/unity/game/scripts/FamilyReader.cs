using PurrNet.Cheetah;
using UnityEngine;

// Whom a Transform has above it and under it
public class FamilyReader : SimulatedIdentity
{
    public Transform child;
    public bool noParent, isRoot, childsRoot, childsParent, childOf, parentless;
    public int children, index;
    public Vector3 rootAt;

    [Simulate]
    void FixedUpdate()
    {
        noParent = transform.parent == null;
        isRoot = transform.root == transform;
        childsRoot = child.root == transform;
        childsParent = child.parent == transform;
        childOf = child.IsChildOf(transform);
        parentless = child.parent == null;
        children = transform.childCount;
        index = child.GetSiblingIndex();
        rootAt = child.root.position;
    }
}
