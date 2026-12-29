using PurrNet.Cheetah;

public class Dog : Animal
{
    protected override BehaviorStatus Call()
    {
        Called = 1;
        return BehaviorStatus.Success;
    }
}
