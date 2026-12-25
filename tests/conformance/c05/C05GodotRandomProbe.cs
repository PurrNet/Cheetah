// C05_determinism_math — Godot 4 .NET (C#): Purr's built-in match Random (Random.NextFloat()) as `GD.Randf()`.

using Godot;
using PurrNet.Cheetah;

public partial class C05RandomProbe : SimulatedIdentity
{
    public float sum;
    public float lastRoll;
    public int rolls;

    [Simulate]
    void Tick()
    {
        float r = GD.Randf();
        lastRoll = r;
        sum = sum + r * Mathf.Sqrt((float)(rolls + 1));
        rolls += 1;
    }
}
