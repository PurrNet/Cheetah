using PurrNet.Cheetah;

public class Post : SimulatedIdentity
{
    public int hp;

    public int Left() => hp;

    [Simulate]
    void Wear() => hp -= 1;
}
