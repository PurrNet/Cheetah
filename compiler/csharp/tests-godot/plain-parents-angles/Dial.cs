using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// Nodes under plain ones (plain-parents.txt) whose angles the match keeps (angles.txt): each is read and set on what the
// node is under, and stays what code set
public partial class Dial : SimulatedIdentity
{
    [Export] public Dial Other;
    public Vector3 Seen;
    public int Asked;

    Dial Which()
    {
        Asked++;
        return Other;
    }

    [Simulate]
    void Own()
    {
        Rotation += new Vector3(0, DeltaTime, 0);
        Rotation *= 2f;
        RotationDegrees = Seen;
        RotationDegrees -= new Vector3(0, 360f, 0);
        Seen = Rotation;
        Seen.Y = RotationDegrees.Y;
        Quaternion = Quaternion;
        GlobalRotation = Seen;
    }

    [Simulate]
    void Others()
    {
        if (Other == null) return; // expect: PCS0902
        Other.Rotation = Seen;
        Other.Rotation += Seen;
        Other.RotationDegrees /= 2f;
        Which().Rotation -= Seen;
        Seen = Other.Rotation;
        Seen = Which().RotationDegrees;
    }
}
