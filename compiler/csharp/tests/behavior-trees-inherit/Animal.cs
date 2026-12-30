using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "TreesInherit", tickRate = 60)]

public struct Main : IScene { }

// A tree of a class others are under: each step runs as the class of the object has it, and so does what a step calls
public abstract class Animal : SimulatedIdentity
{
    public int Marches;
    public int Did;
    public int Rested;
    public int Called;

    static readonly BehaviorTree<Animal> Brain = BehaviorTree<Animal>.Sequence(a => a.March(), a => a.Rest(), a => a.Call());

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup()
    {
        Spawn(new Dog());
        Spawn(new Cat());
        Spawn(new Kitten());
        Spawn(new Hen());
    }

    [Simulate]
    void Think() => Brain.Run(this);

    protected BehaviorStatus March()
    {
        Marches++;
        Act();
        return BehaviorStatus.Success;
    }

    protected virtual void Act() => Did = 1;

    protected virtual BehaviorStatus Rest()
    {
        Rested = 1;
        return BehaviorStatus.Success;
    }

    protected abstract BehaviorStatus Call();
}
