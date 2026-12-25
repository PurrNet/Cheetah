using Godot;
using PurrNet.Cheetah;

// What reparenting refuses: a local place written after a Reparent that keeps the place in the world, and a physics
// body moved into the node tree or made a parent.
public partial class Climber : SimulatedIdentity
{
    public Climber Rope;
    public Crate Box;
    public int Steps;

    [Simulate]
    void Climb()
    {
        Steps += 1;
        if (Steps == 10)
        {
            Reparent(Rope); // expect: PCS0589
            Position = new Vector3(0, 1, 0);
        }
        if (Steps == 20)
        {
            Rope.Reparent(this, true); // expect: PCS0589
            Rope.Quaternion = Quaternion.Identity;
        }
        if (Steps == 30)
        {
            Reparent(Rope, false);
            Position = new Vector3(0, 1, 0);
        }
        if (Steps == 40)
        {
            Reparent(Rope);
            Scale = Vector3.One;
        }
        if (Steps == 50)
            Reparent(Box); // expect: PGC0007
        if (Steps == 60)
            Box.Reparent(this); // expect: PGC0007
        if (Steps == 70)
            AddChild(Box); // expect: PGC0007
        if (Steps == 80)
            Steps = GetChildCount(true); // expect: PGC0003
        if (Steps == 90)
            Box.AddChild(Rope); // expect: PGC0007
    }
}
