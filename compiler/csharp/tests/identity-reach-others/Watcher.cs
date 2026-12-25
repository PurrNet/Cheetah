using PurrNet.Cheetah;

// Reads alone: the other entity's transform as it is, and as the tick started, and a property of its other component
public class Watcher : SimulatedIdentity
{
    public Enemy target;
    public float height;
    public float before;
    public int guard;
    public float ground;

    [Simulate]
    void Watch()
    {
        if (target == null)
            return;
        height = target.Height();
        before = target.Previous().Height();
        guard = target.Guard;
        ground = target.Ground();
    }
}
