using Godot;
using PurrNet.Cheetah;

// Godot's own words: a simulated node class out of its file's name (PCS0526), and a fix that sends the node's `Entity`
// an event (PCS0531)
public partial class BadFiles : SimulatedIdentity
{
    public float Yaw;

    [Simulate]
    void Tick()
    {
        if (Yaw > 360) ToStart();
    }

    void ToStart()
    {
        Yaw = 0;
        Entity.Snap();
    }

    [On<Events.PlayerJoined>]
    async PurrTask Joined(Events.PlayerJoined joined) // expect: PCS0531
    {
        await Wait.Seconds(1f);
        Yaw += 1;
    }
}

public partial class Stray : SimulatedIdentity // expect: PCS0526
{
    public int Count;
}
