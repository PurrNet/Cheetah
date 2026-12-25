using PurrNet.Cheetah;

public class Harvester : Unit
{
    public int carried;

    protected override void Tick()
    {
        if (carried < 0)
            Destroy(this);
    }
}
