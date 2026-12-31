using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// Dial in 2D, whose angle is a number
public partial class Needle : SimulatedIdentity2D
{
    [Export] public Needle Other;
    public float Seen;
    public int Asked;

    Needle Which()
    {
        Asked++;
        return Other;
    }

    [Simulate]
    void Own()
    {
        Rotation += DeltaTime;
        Rotation++;
        RotationDegrees = Seen;
        RotationDegrees -= 360f;
        Seen = Rotation + RotationDegrees;
    }

    [Simulate]
    void Others()
    {
        if (Other == null) return; // expect: PCS0902
        Other.Rotation = Seen;
        Other.RotationDegrees += Seen;
        Other.RotationDegrees++;
        Which().Rotation *= 2f;
        Seen = Other.Rotation;
        Seen = Which().RotationDegrees;
    }
}
