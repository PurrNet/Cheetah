using PurrNet.Cheetah;

public class Crate : SimulatedIdentity, IHeavy
{
    public int Weight => Boards() * 5;

    int Boards() => 3;
}
