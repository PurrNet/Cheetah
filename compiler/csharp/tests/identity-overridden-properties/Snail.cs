using PurrNet.Cheetah;

public class Snail : SimulatedIdentity
{
    public int age = 5, guard;

    [Simulate]
    void Hide()
    {
        guard = 1;
        if (TryGetComponent(out Shell shell)) // expect: PCS0901
            guard = shell.Guard;
    }
}
