using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

namespace Game;

// A first person camera: how it's turned says the same as its angles, so nothing is kept
public partial class Looker : SimulatedIdentity
{
    [Export] public Node3D Head;
    public float Speed;

    [Simulate]
    void Look()
    {
        Rotation -= new Vector3(0, Speed * DeltaTime, 0);
        Head.Rotation = new Vector3(Mathf.Clamp(Head.Rotation.X - Speed * DeltaTime, -1.5f, 1.5f), 0, 0); // expect: PCS0938
        Position += Vector3.Forward.Rotated(Vector3.Up, Rotation.Y) * DeltaTime;
    }
}
