using PurrNet.Cheetah;

public class Lever : SimulatedIdentity, IUsable
{
    public int pulls;

    public int Use(int times)
    {
        pulls += times;
        return pulls;
    }
}
