using PurrNet.Cheetah;
using UnityEngine;

// Layers by their names
public class NamedMask : SimulatedIdentity
{
    public float distance, without;
    public int layer;

    [Simulate]
    void FixedUpdate()
    {
        int mask = LayerMask.GetMask("Enemy");
        distance = Physics.Raycast(transform.position, Vector3.right, out RaycastHit hit, 100f, mask) ? hit.distance : -1;
        layer = LayerMask.NameToLayer("Enemy");
        without = Physics.Raycast(transform.position, Vector3.right, out hit, 100f, ~(1 << LayerMask.NameToLayer("Default"))) ? hit.distance : -1;
    }
}
