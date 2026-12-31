using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

namespace Game;

// Counts its rounds by its angle
public partial class Wheel : SimulatedIdentity2D
{
    [Export] public Hand Hand;
    [Export] public PackedScene HandScene;
    public int Rounds;
    public float Seen;

    [Simulate]
    void Roll()
    {
        Rotation += 3f * DeltaTime;
        if (Rotation >= Mathf.Tau)
        {
            Rotation -= Mathf.Tau;
            Rounds++;
        }
        RotationDegrees++;
        RotationDegrees *= 0.5f;
        Seen = RotationDegrees;
        GlobalRotation = Seen;
        Hand.RotationDegrees += 6f * DeltaTime; // expect: PCS0938
        Hand.Rotation += 6f * DeltaTime;
        Hand.RotationDegrees++;
        Seen = Hand.Rotation + Hand.GlobalRotation;
        Hand.GlobalRotationDegrees = 3f;
    }

    [On<Events.Spawned>]
    void Begin()
    {
        var made = HandScene.Instantiate<Hand>();
        made.RotationDegrees = 400f;
        AddChild(made);
    }
}
