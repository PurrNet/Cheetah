using PurrNet.Cheetah;

// On A's child A1: heals itself and each object above it, each tick
public class Leafer : SimulatedIdentity
{
    [Simulate]
    void Climb() => SendMessageUpwards("Heal", 10);
}
