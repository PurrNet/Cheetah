using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// A character whose step is another class's: Tick is handed what the overrides move and ask
public abstract partial class Walker : SimulatedCharacterBody3D
{
    [Simulate] void Tick() => Steer();
    protected abstract void Steer();
}
