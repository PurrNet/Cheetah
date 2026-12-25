using Godot;
using PurrNet.Cheetah;

public partial class Truck : Machine
{
    protected override void Work() => EngineForce = 400f;
}
