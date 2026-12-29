using PurrNet.Cheetah;

public class Cat : Animal
{
    public int Purrs;

    // Its own tree, of a step the class above has
    static readonly BehaviorTree<Cat> Prowl = BehaviorTree<Cat>.Selector(c => c.March());

    [Simulate]
    void Stalk() => Prowl.Run(this);

    protected override void Act() => Did = 2;

    protected override BehaviorStatus Call()
    {
        Called = 2;
        Purrs++;
        return BehaviorStatus.Success;
    }
}
