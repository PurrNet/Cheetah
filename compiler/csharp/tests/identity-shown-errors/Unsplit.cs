// A class with a View takes a part Purr writes: it is `partial`, or it is told the word to add.
using PurrNet.Cheetah;
using UnityEngine;

public class Unsplit : SimulatedIdentity // expect: PCS0540
{
    public int heat;
    public Animator animator;

    [Simulate]
    void Step()
    {
        heat += 1;
        View(() => animator.SetTrigger("Step"));
    }
}
