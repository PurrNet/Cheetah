using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "GodotBehaviorTreesTest", tickRate = 60)]

public struct Main : IScene { }
public struct RoundReset : IEvent { public int Count; }

public partial class Guard : SimulatedIdentity
{
    public bool SeesTarget;
    public int Attacks;
    public int Patrols;
    public BehaviorStatus LastStatus;

    static readonly BehaviorTree<Guard> Tree = BehaviorTree<Guard>.Selector(
        BehaviorTree<Guard>.Sequence(g => g.See(), g => g.Attack()),
        BehaviorTree<Guard>.Sequence(g => g.Patrol(), BehaviorTree<Guard>.Wait(3))
    );

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup()
    {
        Spawn(new Guard());
    }

    [Simulate]
    void Think()
    {
        LastStatus = Tree.Run(this);
    }

    [On<RoundReset>]
    void Restart(RoundReset reset)
    {
        Patrols = reset.Count;
        ClearTarget();
        Entity.Snap();
    }

    BehaviorStatus See() => SeesTarget ? BehaviorStatus.Success : BehaviorStatus.Failure;

    BehaviorStatus Attack()
    {
        Attacks += 1;
        return BehaviorStatus.Running;
    }

    BehaviorStatus Patrol()
    {
        Patrols += 1;
        Announce();
        return BehaviorStatus.Success;
    }

    void ClearTarget()
    {
        SeesTarget = false;
        Tree.Reset(this);
    }

    // The only broadcast is behind a tree leaf and this helper.
    void Announce()
    {
        Match.Send(new RoundReset { Count = Patrols });
    }
}
