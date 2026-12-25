using UnityEngine;
using PurrNet.Cheetah;

public class Herald : SimulatedIdentity                             // expect: PCS0540
{
    public Animator animator;

    [ViewCall] void Blow() => animator.SetTrigger("Blow");

    [On<Struck>] void Hit(Struck s) => Blow();
}
