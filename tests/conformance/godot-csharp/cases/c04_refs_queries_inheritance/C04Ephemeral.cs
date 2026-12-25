using PurrNet.Cheetah;

public partial class C04Ephemeral : SimulatedIdentity
{
    public int Life = 15;
    public int Touches;

    public void Touch()
    {
        Touches += 1;
    }

    [Simulate]
    void Tick()
    {
        Life -= 1;
        if (Life <= 0)
            QueueFree();
    }
}
