using PurrNet.Cheetah;

public class Den : SimulatedIdentity, IHowl
{
    public int howls;

    public void Howl()
    {
        howls += 1;
    }
}
