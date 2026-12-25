using PurrNet.Cheetah;

// The same event under a name of the class's own
public class Floor : SimulatedIdentity
{
    public int bumps;

    [On<Events.Touched>]
    void Bump(Events.Touched t)
    {
        if (!t.trigger) bumps += 1;
    }
}
