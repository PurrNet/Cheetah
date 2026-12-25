using PurrNet.Cheetah;

public class Gatherer : Worker
{
    Node node;
    public int carried, switches, idle;

    protected override void Tick()
    {
        base.Tick();
        FindWork();
        if (ticks % 3 == 0 && node != null)
            node.Release();
    }

    void FindWork()
    {
        if (node != null && !node.IsDepleted && node.Reserve()) // expect: PCS0902
        {
            carried += node.Take(3);
            return;
        }
        node = Node.FindBest();
        switches++;
        if (node != null && node.Reserve())
            carried += node.Take(3);
        else
            idle++;
    }
}
