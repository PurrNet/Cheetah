using PurrNet.Cheetah;
using UnityEngine;

// None, for itself
public class Hunter : SimulatedIdentity
{
    public GameObject yard;
    public Target target;
    public bool top;

    [Simulate] public void OnTick()
    {
        if (target == null)
        {
            Instantiate(yard);
            return;
        }
        target.transform.SetParent(null, false);
        top = target.transform.root == target.transform;
    }
}
