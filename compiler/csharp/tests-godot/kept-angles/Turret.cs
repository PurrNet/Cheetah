using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

namespace Game;

// Turns another, through a function too, and lets go of its own angles in each way there is
public partial class Turret : SimulatedIdentity
{
    [Export] public Gun Gun;
    [Export] public PackedScene BoltScene;
    public List<Gun> Guns = new();
    public Vector3 Seen;

    Gun Nearest() => Guns.Count > 0 ? Guns[0] : Gun;

    static void Raise(Node3D what, float by)
    {
        what.RotationDegrees += new Vector3(by, 0, 0); // expect: PCS0938
        what.Rotation *= 0.5f;
    }

    [Simulate]
    void Aim()
    {
        Gun.Rotation += new Vector3(DeltaTime, 0, 0); // expect: PCS0938
        Nearest().Rotation -= new Vector3(DeltaTime, 0, 0); // expect: PCS0938
        Seen = Nearest().RotationDegrees;
        Raise(Gun, DeltaTime);
        var turned = Rotation;
        turned.X += DeltaTime;
        Rotation = turned;
        Rotation = new Vector3(Rotation.X + DeltaTime, Rotation.Y, 0.3f);
        Rotation /= 2f;
        Seen = Rotation;
        Quaternion = Quaternion;
        Seen = Rotation;
        if (DeltaTime > 1f) GlobalPosition += Vector3.Up;
        Gun.GlobalRotation = Vector3.Zero;
        Position += Vector3.Up;
        Seen = GlobalRotationDegrees;
    }

    // From a list of its own
    [Simulate]
    void Swing()
    {
        var these = new List<Bolt>();
        foreach (var bolt in FindAll<Bolt>())
            these.Add(bolt);
        foreach (var bolt in these)
            bolt.Rotation += new Vector3(DeltaTime, 0, 0);
    }

    [On<Events.Spawned>]
    void Begin()
    {
        Guns.Add(Gun);
        var made = BoltScene.Instantiate<Bolt>();
        made.Rotation = new Vector3(0, 7, 0);
        AddChild(made);
        var other = BoltScene.Instantiate<Bolt>();
        other.RotationDegrees = Seen * 2f;
        AddChild(other);
        AddChild(BoltScene.Instantiate<Bolt>());
    }
}
