using PurrNet.Cheetah;
using UnityEngine;

// Plays one of its animator's states, or fades into it, and tells where the animator is each tick
public class StatePlayer : SimulatedIdentity
{
    public string state = "B";
    public string other = ""; // the one for `again`, where it isn't the same
    public int at = 20, again = -1, layer = 0;
    public float from = -1, fade = -1, otherFade = -1; // less than 0: none is given
    public bool seconds;
    public int ticks;
    public bool inA, inB, toB, fading;
    public float through, next, part;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        PurrAnimator anim = GetComponent<PurrAnimator>();
        AnimatorStateInfo now = anim.GetCurrentAnimatorStateInfo(layer), then = anim.GetNextAnimatorStateInfo(layer);
        inA = now.IsName("A");
        inB = now.IsName("B");
        toB = then.IsName("B");
        through = now.normalizedTime;
        next = then.normalizedTime;
        fading = anim.IsInTransition(layer);
        part = fading ? anim.GetAnimatorTransitionInfo(layer).normalizedTime : 0;
        if (ticks == at) Go(anim, state, fade);
        if (ticks == again) Go(anim, other == "" ? state : other, otherFade);
    }

    void Go(PurrAnimator anim, string to, float over)
    {
        if (over >= 0 && seconds) anim.CrossFadeInFixedTime(to, over, layer, Mathf.Max(from, 0));
        else if (over >= 0) anim.CrossFade(to, over, layer, Mathf.Max(from, 0));
        else if (from < 0) anim.Play(to, layer);
        else if (seconds) anim.PlayInFixedTime(to, layer, from);
        else anim.Play(to, layer, from);
    }
}
