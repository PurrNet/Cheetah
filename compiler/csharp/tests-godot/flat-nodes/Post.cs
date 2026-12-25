using PurrNet.Cheetah;

public partial class Post : SimulatedIdentity2D
{
    public float Across;

    [Simulate]
    void Step() => Across = Position.X;
}
