// What the match's animator is refused, each with what to write: Unity's own Animator in simulated code (the
// match's is PurrAnimator, and a wrap is for one only shown), PurrAnimator's members the match has nothing of, a
// name worked out while the game runs where a hash is compared, a bone kept or set, IK this machine's own code sets
// where it runs once (an [On<T>, Local] handler's or a View's would hold a frame; a [View]'s is this machine's own, and
// no error), Unity's OnAnimatorIK (the match solves the goals a tick sets), and a StateMachineBehaviour.

using PurrNet.Cheetah;
using UnityEngine;

public partial class Wrong : SimulatedIdentity
{
    public Animator animator;
    public string named;
    public float speed;
    public Vector3 at;
    public bool yes;
    public Wrong rival;

    [Simulate]
    void UnitysOwn()
    {
        var own = GetComponent<Animator>(); // expect: PCS0548
        animator.SetTrigger("Hit"); // expect: PCS0548
    }

    // This machine's own code reaches Unity's Animator as it is: no error
    [Simulate]
    void Shown()
    {
        View(() => animator.SetTrigger("Hit"));
    }

    [View] void Show() => animator.SetBool("Running", speed > 0);

    [Simulate]
    void Members()
    {
        var anim = GetComponent<PurrAnimator>();
        yes = anim.runtimeAnimatorController != null; // expect: PCS0533
        yes = anim.hasRootMotion; // expect: PCS0533
        anim.CrossFade("Jab", 0.1f, 0, 0f, 0.5f); // expect: PCS0533
    }

    [Simulate]
    void Names()
    {
        var anim = GetComponent<PurrAnimator>();
        var state = anim.GetCurrentAnimatorStateInfo(0);
        yes = state.IsName(named); // expect: PCS0538
        speed = PurrAnimator.StringToHash(named); // expect: PCS0538
        var transition = anim.GetAnimatorTransitionInfo(0);
        speed = transition.duration; // expect: PCS0533
        yes = transition.IsName("Jab -> Idle"); // expect: PCS0533
    }

    [Simulate]
    void Bones()
    {
        var anim = GetComponent<PurrAnimator>();
        var head = anim.GetBoneTransform(HumanBodyBones.Head); // expect: PCS0533
        at = anim.GetBoneTransform(HumanBodyBones.Head).lossyScale; // expect: PCS0533
    }

    [Simulate]
    void Anothers()
    {
        rival.GetComponent<PurrAnimator>().SetTrigger("Taunted");
        rival.GetComponent<PurrAnimator>().Previous().SetTrigger("Taunted"); // expect: PCS0528
        at = rival.GetComponent<PurrAnimator>().Previous().deltaPosition; // expect: PCS0515
    }

    // IK is set in the tick, where the match solves it, or every frame in a [View], this machine's own
    [View] void Feet() => GetComponent<PurrAnimator>().SetIKPosition(AvatarIKGoal.LeftFoot, at);

    [On<Hurt>, Local] void Flinch() => GetComponent<PurrAnimator>().SetLookAtWeight(1); // expect: PCS0533

    [Simulate]
    void Glance()
    {
        View(() => GetComponent<PurrAnimator>().SetLookAtPosition(at)); // expect: PCS0533
    }

    // ...and there is no callback
    void OnAnimatorIK(int layerIndex) { } // expect: PCS0533
}

public struct Hurt : IEvent { }

// ...nor a StateMachineBehaviour that reaches it
public class Combo : StateMachineBehaviour // expect: PCS0533
{
    public override void OnStateEnter(Animator animator, AnimatorStateInfo stateInfo, int layerIndex) =>
        animator.GetComponent<PurrAnimator>().SetInteger("Combo", 0);
}
