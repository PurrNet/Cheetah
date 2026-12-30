using PurrNet.Cheetah;

public class RedAnt : Ant
{
    public override int Rank => level * 3;

    [Command, WithOwnership]
    public void Fetch() => Carry();

    [Simulate]
    void Tick() => Fetch();
}
