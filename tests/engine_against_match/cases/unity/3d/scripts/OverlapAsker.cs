using PurrNet.Cheetah;
using UnityEngine;

// What overlaps a shape at its own place
public class OverlapAsker : SimulatedIdentity
{
    public float size = 0.5f;
    public int spheres, boxes, capsules;
    public bool sphere, box, capsule;

    [Simulate]
    void FixedUpdate()
    {
        Vector3 at = transform.position;
        spheres = Physics.OverlapSphere(at, size).Length;
        boxes = Physics.OverlapBox(at, Vector3.one * size, Quaternion.identity).Length;
        capsules = Physics.OverlapCapsule(at - Vector3.up * size, at + Vector3.up * size, size).Length;
        sphere = Physics.CheckSphere(at, size);
        box = Physics.CheckBox(at, Vector3.one * size);
        capsule = Physics.CheckCapsule(at - Vector3.up * size, at + Vector3.up * size, size);
    }
}
