using PurrNet.Cheetah;

// An object of each of the project's two scenes (RunnerSetup.Scenes): which of them the match has shows by it
public partial class Placed : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void Count() => ticks++;
}
