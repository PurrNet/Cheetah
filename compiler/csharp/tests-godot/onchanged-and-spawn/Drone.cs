using Godot;
using PurrNet.Cheetah;

[assembly: Settings(title = "OnChangedAndSpawn", tickRate = 60)]

public struct Main : IScene { }

public partial class Drone : SimulatedIdentity
{
    public float Heat;
    public int Changes;
    [Local] public float LastDelta;

    [Simulate]
    public void Step()
    {
        Heat += 1.0f;
    }

    [OnChanged(nameof(Heat))]
    void OnHeat(float oldHeat, float newHeat)
    {
        if (newHeat > oldHeat) Changes += 1;
    }

    [OnChanged(nameof(Heat)), Local, Verified]
    void OnHeatLocal(float oldHeat, float newHeat)
    {
        LastDelta = newHeat - oldHeat;
    }
}
