using PurrNet.Cheetah;

public class Scout : SimulatedIdentity
{
    public int Steps;
    public Scout Friend;

    static readonly BehaviorTree<Scout> Legs = BehaviorTree<Scout>.Selector(s => s.Step());
    static BehaviorTree<Scout> Loose = BehaviorTree<Scout>.Selector(s => s.Step()); // expect: PCS0595
    static readonly BehaviorTree<Scout> Bare; // expect: PCS0595
    static readonly BehaviorTree<Scout> Counted = BehaviorTree<Scout>.Repeat(Count(), s => s.Step()); // expect: PCS0595
    static readonly BehaviorTree<Scout> Given = BehaviorTree<Scout>.Selector(s => s.Go(2)); // expect: PCS0595

    static int Count() => 3;

    [Simulate]
    void Think()
    {
        Legs.Run(this);
        Legs.Reset(Friend); // fine: another's starts over
        Legs.Run(Friend); // expect: PCS0595
    }

    BehaviorStatus Go(int steps)
    {
        Steps += steps;
        return BehaviorStatus.Success;
    }

    BehaviorStatus Step() => Go(1);
}
