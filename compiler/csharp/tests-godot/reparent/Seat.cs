using Godot;
using PurrNet.Cheetah;

// A seat that counts and walks what rides it: GetChildCount, GetChild(i) and GetChild<T>(i), and moves another node's
// place in the world.
public partial class Seat : SimulatedIdentity
{
    public int Riders;
    public Rider Last;

    [Simulate]
    void Count()
    {
        Riders = GetChildCount();
        for (int i = 0; i < GetChildCount(); i++)
        {
            var child = GetChild<Rider>(i);
            if (child == null)
                continue;
            child.Steps += 1;
        }
        if (GetChildCount() > 0)
        {
            Node first = GetChild(0);
            if (first is Rider r)
                r.Steps += 1;
        }
        if (Last != null)
        {
            Last.GlobalPosition = new Vector3(0, 2, 0);
            Last.Position += new Vector3(0, 0, 1);
            if (Last.GetParent() == this)
                Riders += Last.GetChildCount();
        }
    }
}
