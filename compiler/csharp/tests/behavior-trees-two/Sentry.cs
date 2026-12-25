using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "TwoTrees", tickRate = 60)]

public struct Main : IScene { }

// Two trees of one class, both run each tick: each goes on from where it was, whatever the other does
public class Sentry : SimulatedIdentity
{
    const int Rest = 3;

    public int Steps;
    public int Shouts;
    public bool Startled;

    static readonly BehaviorTree<Sentry> Legs = BehaviorTree<Sentry>.Sequence(
        BehaviorTree<Sentry>.Wait(Rest), s => s.Step());

    static readonly BehaviorTree<Sentry> Voice = BehaviorTree<Sentry>.Selector(
        BehaviorTree<Sentry>.Cooldown(5, s => s.Shout()));

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup() => Spawn(new Sentry());

    [Simulate]
    void Think()
    {
        Legs.Run(this);
        Voice.Run(this);
        if (!Startled) return;
        Startled = false;
        Legs.Reset(this); // Its legs alone start over
    }

    BehaviorStatus Step()
    {
        Steps++;
        return BehaviorStatus.Success;
    }

    BehaviorStatus Shout()
    {
        Shouts++;
        return BehaviorStatus.Success;
    }
}
