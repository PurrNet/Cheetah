using PurrNet.Cheetah;
using UnityEngine;
using Transform = UnityEngine.Transform;

// A Transform handed to a method the class's own calls: the parameter says nothing either. And a local given the
// field: what it holds is whatever its lines give it, so the read is said where the schedule says so, and the local
// is not told to be typed
public class Mortar : SimulatedIdentity
{
    public Transform target;

    [Simulate]
    void Lob()
    {
        if (target == null) return;
        Toward(target);
    }

    void Toward(Transform at)
    {
        transform.localPosition += (at.localPosition - transform.localPosition) * Match.deltaTime; // expect: PCS0902 PCS0911
    }

    [Simulate]
    void Turn()
    {
        var aim = target;
        if (aim == null) return;
        transform.localRotation = Quaternion.LookRotation(aim.localPosition - transform.localPosition); // expect: PCS0902
    }
}
