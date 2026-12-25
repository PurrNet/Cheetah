using PurrNet.Cheetah;

// Not chosen, and simulated already, with a refusal of its own the port didn't cause: the port doesn't say it.
public class Counter : SimulatedIdentity
{
    public int count;

    public void Bump()
    {
        count += 1;
    }
}
