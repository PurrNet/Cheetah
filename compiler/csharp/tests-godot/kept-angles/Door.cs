using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

namespace Game;

// Reads back what it set
public partial class Door : SimulatedIdentity
{
    public int Rounds;

    [Simulate]
    void Turn()
    {
        RotationDegrees += new Vector3(0, 350f * DeltaTime, 0);
        if (RotationDegrees.Y >= 360f)
        {
            RotationDegrees -= new Vector3(0, 360f, 0);
            Rounds++;
        }
    }
}
