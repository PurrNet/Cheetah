using PurrNet.Cheetah;

// Sends the event to a Crate through a reference, then gains a Chest, which brings the Crate above it, and on its
// eighth tick loses the Crate, which takes the Chest under it.
public partial class Knocker : SimulatedIdentity
{
    public Crate box;
    public int ticks;

    [Simulate]
    void Tick()
    {
        ticks++;
        box.entity.Send(new Knock { times = ticks });
        Sent(ticks);
        if (ticks == 4)
            AddComponent<Chest>();
        if (ticks == 8)
            RemoveComponent<Crate>();
    }

    partial void Sent(int times);
}
