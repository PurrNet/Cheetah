using PurrNet.Cheetah;

public partial class Shield : SimulatedComponent
{
    public int Power = 1;
    public int Boosts;
    public int Ticks;

    public void Boost(int by)
    {
        Power += by;
        Boosts++;
    }

    [Simulate]
    void Count() => Ticks++;
}
