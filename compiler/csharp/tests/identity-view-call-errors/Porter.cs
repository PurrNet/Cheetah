using UnityEngine;
using PurrNet.Cheetah;

// A helper the simulation calls, whose lines are all this machine's: the refusal names the mark
public partial class Porter : SimulatedIdentity
{
    public Animator animator;

    void Wave() => animator.SetTrigger("Wave");                    // expect: PCS0548

    [On<Struck>] void Hit(Struck s) => Wave();
}
