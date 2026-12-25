using PurrNet.Cheetah;
using UnityEngine;

// A line of simulated code that reaches Unity's objects is wrapped where it stands (PCS0548's first fix), and a class
// with a View takes a part Purr writes (PCS0540): its fix adds `partial`, to the class and to what it is nested in.
public partial class Shown : SimulatedIdentity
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

static partial class Outer
{
    partial class Inner : SimulatedIdentity
    {
        public int heat;
        public Animator animator;

        [Simulate]
        void Step()
        {
            heat += 1;
            View(() => animator.SetBool("Hot", heat > 3));
        }
    }
}
