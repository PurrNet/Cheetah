using Godot;
using PurrNet.Cheetah;

[assembly: Settings(title = "GodotCSharpAnimator", tickRate = 60)]

public struct Main : IScene { }

public partial class Fighter : SimulatedIdentity
{
    PurrAnimator anim;
    public bool punch;
    public float velocity;
    public bool attacking;

    [On<Events.EarlySpawned>]
    void Setup() => anim = GetNode<PurrAnimator>("PurrAnimator");

    [Simulate]
    void Drive()
    {
        if (punch)
        {
            anim.SetTrigger("Punch");
            punch = false;
        }
        anim.SetFloat("Speed", velocity);
        anim.SetBool("Blocking", false);
        anim.SetInteger("Combo", 2);
    }

    [Simulate]
    void Watch(PurrAnimator a)
    {
        var s = a.GetCurrentAnimatorStateInfo(0);
        attacking = s.IsName("Jab") && s.normalizedTime > 0.3f;
        if (a.IsInTransition(0))
        {
            var tr = a.GetAnimatorTransitionInfo(0);
            if (tr.IsUserName("Dodge") || tr.duration > 0.5f)
                attacking = false;
        }
    }
}
