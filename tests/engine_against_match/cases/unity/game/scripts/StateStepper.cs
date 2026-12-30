using PurrNet.Cheetah;
using UnityEngine;

// Plays an animator's state B, and tells which it's in
public class StateStepper : SimulatedIdentity
{
    public int playAt = -1, fadeAt = -1, ticks;
    public bool inA, inB, toB;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        PurrAnimator anim = GetComponent<PurrAnimator>();
        AnimatorStateInfo now = anim.GetCurrentAnimatorStateInfo(0);
        inA = now.IsName("A");
        inB = now.IsName("B");
        toB = anim.GetNextAnimatorStateInfo(0).IsName("B");
        if (ticks == playAt) anim.Play("B", 0, 0.25f);
        if (ticks == fadeAt) anim.CrossFade("B", 0.3f);
    }
}
