using PurrNet.Cheetah;

public class Hen : Animal
{
    protected override BehaviorStatus Rest()
    {
        Rested = 4;
        return BehaviorStatus.Failure;
    }

    protected override BehaviorStatus Call()
    {
        Called = 4;
        return BehaviorStatus.Success;
    }
}
