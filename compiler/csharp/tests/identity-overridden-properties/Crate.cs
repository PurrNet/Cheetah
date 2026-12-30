using PurrNet.Cheetah;

public class Crate : SimulatedIdentity, IHeavy
{
    public int Weight => Boards() * 5;
    public int Worth => Weight + 1;

    int Boards() => 3;
}
