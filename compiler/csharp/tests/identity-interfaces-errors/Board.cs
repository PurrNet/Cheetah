using PurrNet.Cheetah;

// Implements IShown beside the Poster asset; its own code calls it
public class Board : SimulatedIdentity, IShown
{
    public int shows;

    public void Show() => shows++;

    [Simulate]
    void Tick()
    {
        Show();
    }
}
