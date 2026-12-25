using PurrNet.Cheetah;
using UnityEngine;

// A GameObject's field, asked for a component the method changes of its own entity
public class Tower : SimulatedIdentity
{
    public GameObject target;
    public int seen;

    [Simulate]
    void Leech()
    {
        if (target == null) return;
        GetComponent<Health>().hp += target.GetComponent<Health>().hp > 0 ? 1 : 0; // expect: PCS0902 PCS0911 PCS0938
    }

    // What is asked of the object on the way to the component is the object's still
    [Simulate]
    void Drain()
    {
        if (target == null) return;
        GetComponent<Health>().hp -= target.transform.GetComponent<Health>().hp > 5 ? 1 : 0; // expect: PCS0902 PCS0911 PCS0938
    }

    // The same read where the method changes no Health: it costs no thread, and nothing is said or asked
    [Simulate]
    void Watch()
    {
        if (target != null) seen = target.GetComponent<Health>().hp; // expect: PCS0938
    }
}
