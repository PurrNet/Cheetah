using PurrNet.Cheetah;
using UnityEngine;

// The same reads through a field typed by the class it holds: no Typed is an Enemy, so neither reads what it changes
public class Typed : SimulatedIdentity
{
    public Enemy target;

    [Simulate]
    void Leech()
    {
        if (target == null) return;
        GetComponent<Health>().hp += target.GetComponent<Health>().hp > 0 ? 1 : 0; // expect: PCS0938
    }

    [Simulate]
    void Face()
    {
        if (target == null) return;
        transform.localRotation = Quaternion.LookRotation(target.transform.localPosition - transform.localPosition);
    }
}
