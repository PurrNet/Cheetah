// A fighter driven by the match's animator, PurrAnimator, with Unity's Animator's members: the class keeps its own
// in a field, sets its parameters and plays its states before the package's step, and reads what this tick played
// after it (its state, a transition, a bone's place in the world, the root's motion). Each name is a fact for the
// bake, which checks it against the controllers of the prefabs the class is on.

using PurrNet.Cheetah;
using UnityEngine;

public class Fighter : SimulatedIdentity
{
    static readonly int Kick = Animator.StringToHash("Kick");
    const string Block = "Block";

    PurrAnimator anim;
    public bool punch, kick, guard, hitboxOpen;
    public float velocity, frames;
    public int combo;
    public Vector3 hand, moved;
    public Quaternion handTurn, turned;

    void Awake() => anim = GetComponent<PurrAnimator>();

    // Sets and plays: before the step, so this tick plays what it sets
    [Simulate]
    void Drive()
    {
        if (punch) anim.SetTrigger("Punch");
        if (kick) anim.SetTrigger(Kick);
        anim.ResetTrigger("Hurt");
        anim.SetFloat("Speed", velocity);
        anim.SetFloat("Speed", velocity, 0.1f, Match.deltaTime); // Unity's damper, the tick's time
        anim.SetBool(Block, guard);
        anim.SetInteger("Combo", combo);
        anim.SetLayerWeight(1, guard ? 1f : 0f);
        anim.speed = 1.5f;
        anim.applyRootMotion = true;
        if (combo > 3) anim.CrossFade("Finisher", 0.1f);
        if (combo > 5) anim.CrossFadeInFixedTime("Finisher", 0.2f, 0, 0.1f);
        if (combo > 7) anim.Play("Idle", 0, 0f);
        if (combo > 9) anim.Play("Base Layer.Idle");
        if (combo > 11) anim.PlayInFixedTime(Kick, -1, 0.5f);
        if (combo > 20) anim.Rebind();
    }

    // Reads: after the step, so it reads what this tick played
    [Simulate]
    void Watch()
    {
        var state = anim.GetCurrentAnimatorStateInfo(0);
        frames = state.normalizedTime * state.length;
        hitboxOpen = state.IsName("Jab") && state.normalizedTime > 0.3f && state.normalizedTime < 0.5f || state.IsTag("Attack");
        if (anim.IsInTransition(0))
        {
            var transition = anim.GetAnimatorTransitionInfo(0);
            if (transition.IsUserName("Dodge") || transition.anyState)
                frames = transition.normalizedTime;
        }
        var next = anim.GetNextAnimatorStateInfo(0);
        if (next.shortNameHash == Kick || next.fullPathHash != 0 && next.loop)
            frames += next.speed * next.speedMultiplier;
        hand = anim.GetBoneTransform(HumanBodyBones.RightHand).position;
        handTurn = anim.GetBoneTransform(HumanBodyBones.RightHand).rotation;
        moved = anim.deltaPosition;
        turned = anim.deltaRotation;
        combo = anim.GetInteger("Combo") + (anim.GetBool(Block) ? 1 : 0) + (int)anim.GetFloat("Speed") + anim.layerCount + anim.parameterCount
            + anim.GetLayerIndex("Upper");
        if (anim.HasState(0, Animator.StringToHash("Jab")) && anim.GetLayerWeight(1) > 0 && anim.isHuman)
            combo++;
    }

    // A clip's event, the game's own
    [On<HitboxOn>] void Open(HitboxOn e) => hitboxOpen = e.radius > 0;
}
