using PurrNet.Cheetah;

public class Trio : SimulatedIdentity
{
    // What needs a Health and an Odd beside each Trio
    [Simulate]
    void Count(Health health, Odd odd)
    {
        health.hp += odd.fine;
    }
}
