using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

namespace Game;

// Turns layers of tiles by the angle each has: its body has it where its tiles are solid, and its Transform where not
public partial class Board : SimulatedIdentity2D
{
    [Export] public TileMapLayer Ground;
    [Export] public TileMapLayer Plants; // (never read back)
    [Export] public TileMapLayer[] Others;
    public float Angle;
    public int At;

    [Simulate]
    void Turn()
    {
        Ground.Rotation += DeltaTime; // expect: PCS0938
        Ground.RotationDegrees -= 90f;
        Ground.RotationDegrees++;
        Angle = Ground.Rotation + Ground.RotationDegrees + Ground.GlobalRotation;
        Ground.GlobalRotationDegrees = 90f;
        Plants.Rotation = DeltaTime; // expect: PCS0938
        Plants.RotationDegrees = 90f;
        Plants.Rotation--;
        Next().Rotation *= 2f; // expect: PCS0938
        Next().Rotation = 7f;
        Next().Position += Vector2.Right;
        Angle = Next().RotationDegrees;
    }

    TileMapLayer Next() => Others[At++ % Others.Length];
}
