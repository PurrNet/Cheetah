using PurrNet.Cheetah;
using UnityEngine;
using Transform = UnityEngine.Transform;

// A Transform's field, read where the method changes its own Transform
public class Turret : SimulatedIdentity
{
    public Transform target;

    [Simulate]
    void Face()
    {
        if (target == null) return;
        transform.localRotation = Quaternion.LookRotation(target.localPosition - transform.localPosition); // expect: PCS0902 PCS0911
    }

    // Its place in the world, which is read of what is above the entity too
    [Simulate]
    void Scale()
    {
        if (target == null) return;
        transform.localScale = Vector3.one * target.position.y; // expect: PCS0902
    }
}
