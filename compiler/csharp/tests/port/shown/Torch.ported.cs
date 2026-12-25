using PurrNet.Cheetah;
using UnityEngine;

// A torch that grows hotter, and whose flame shows its heat.
public partial class Torch : SimulatedIdentity
{
    public int heat;
    public Animator flame;

    [Simulate]
    void OnTick()
    {
        heat += 1;
        View(() => flame.SetInteger("Heat", heat));
    }
}
