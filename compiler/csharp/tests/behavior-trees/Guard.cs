using UnityEngine;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "BehaviorTreesTest", tickRate = 60)]

public struct Main : IScene { }
public struct RoundReset : IEvent { public int Count; }

public class Guard : SimulatedIdentity
{
    public bool SeesTarget;
    public int Attacks;
    public int Patrols;
    public BehaviorStatus LastStatus;
    public Guard Partner;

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
        entity.Snap();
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
        Match.Send(new RoundReset { Count = Patrols });
        return BehaviorStatus.Success;
    }

    // Both reads share a local, and the reset is one Edit of the Guard, which holds its place in the tree
    [Simulate]
    static void Recycle()
    {
        foreach (var unit in FindAll<Guard>())
        {
            var attacks = unit.Attacks;
            var patrols = unit.Patrols;
            if (attacks + patrols < 100) continue;
            unit.ClearTarget();
        }
    }

    void ClearTarget()
    {
        SeesTarget = false;
        Tree.Reset(this);
    }

    [Simulate]
    void Rouse()
    {
        if (SeesTarget && Partner != null) StartOver(Partner);
    }

    // Another's place in the tree, by a method that is one line
    static void StartOver(Guard other) => Tree.Reset(other);
}
