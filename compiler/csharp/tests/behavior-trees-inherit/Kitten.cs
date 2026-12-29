using PurrNet.Cheetah;

public class Kitten : Cat
{
    protected override BehaviorStatus Rest()
    {
        base.Rest();
        Rested += 2;
        return BehaviorStatus.Success;
    }
}
