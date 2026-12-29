using PurrNet.Cheetah;

public class Puck : SimulatedIdentity
{
    public int health = 10;
    public int woke;

    // What the line that spawned it set is there to read, though that line came after others
    [On<Events.EarlySpawned>]
    void OnEarlySpawned() => woke = health;
}
