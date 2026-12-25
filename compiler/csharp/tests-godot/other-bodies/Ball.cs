using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Other bodies", tickRate = 60)]

public struct Main : IScene { }

// A ball whose methods change its body, one of them its own field too
public partial class Ball : SimulatedRigidBody3D
{
    public float Power = 3f;
    public int Kicks;
    public void Kick() { LinearVelocity = Vector3.Up * Power; }
    public void Count() { Kick(); Kicks += 1; }
    public void Stop() { LinearVelocity = Vector3.Zero; }
}
