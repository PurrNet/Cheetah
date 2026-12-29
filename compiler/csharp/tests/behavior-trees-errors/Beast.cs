using PurrNet.Cheetah;

// A class under it overrides a step: what runs is the object's, which a command can't pick for a tree
public class Beast : SimulatedIdentity
{
    static readonly BehaviorTree<Beast> Voice = BehaviorTree<Beast>.Selector(b => b.Bark());

    [Command, WithOwnership]
    void Order() => Voice.Run(this); // expect: PCS0595

    [Command, WithOwnership]
    void Ask() => Speak();

    void Speak() => Voice.Run(this);

    protected virtual BehaviorStatus Bark() => BehaviorStatus.Failure;
}
