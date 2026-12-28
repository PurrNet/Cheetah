// The animator's step against other methods: a method that sets its animator is before the step and one that only
// reads it after, ordered against another method or not. Pose, Ready and Look keep their side
// of the step beside their [After]; Peek, before a method that is before the step, and Late, after one that is after
// it, are left where they say, which the other side too would be a loop. Tilt says nothing of its own, but Glimpse,
// after the step, says it is before Tilt: so Tilt is after the step too. Finish, after every other method
// (Stages.Tick) and setting its animator, is before the step and after every method but those after it. Settle says it's
// after the step, and Prepare before it, by the stage's name.

using PurrNet.Cheetah;
using UnityEngine;

public class Poser : SimulatedIdentity
{
    public int ticks;
    public float seen;

    [Simulate] void Count() => ticks += 1;

    [Simulate, After(nameof(Count))] void Pose(PurrAnimator animator) => animator.SetFloat("Speed", ticks);

    [Simulate, After<Leaner>] void Ready(PurrAnimator animator) => animator.SetBool("Ready", true);

    [Simulate, After(nameof(Count))] void Look(PurrAnimator animator) => seen = animator.GetFloat("Speed");

    [Simulate, Before(nameof(Pose))] void Peek(PurrAnimator animator) => seen = animator.GetFloat("Speed");

    [Simulate, After(nameof(Look))] void Late(PurrAnimator animator) => animator.SetFloat("Speed", seen);

    [Simulate, After(PurrNet.Cheetah.Game.Animator.AnimatorStages.Step), Before(nameof(Tilt))]
    void Glimpse(PurrAnimator animator) => seen = animator.GetFloat("Speed");

    [Simulate] void Tilt(PurrAnimator animator) => animator.SetFloat("Speed", seen + 1);

    [Simulate, After(Stages.Tick)] void Finish(PurrAnimator animator) => animator.SetBool("Done", ticks > 2);

    [Simulate, After(Stages.Animation)] void Settle() => ticks += 1;

    [Simulate, Before(Stages.Animation)] void Prepare() => ticks += 1;
}
